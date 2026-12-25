/* render_command.h: engine -> render thread command mailbox. */

// Each test gets its own mailbox; g_render_mailbox is the engine global the mailbox functions use.
#define TESTS_MAILBOX_COMMANDS 2048 // what the tests' mailbox takes a frame (the engine's: limits.max_render_commands)

struct tests_mailbox_fixture_t
{
	render_mailbox_t *previous;
	render_mailbox_t mailbox;
	arena_t arena;
	
	tests_mailbox_fixture_t()
	{
		previous = g_render_mailbox;
		arena = push_arena(&g_memory.permanent, Megabyte(1));
		RenderMailBoxInit(&mailbox, &arena, TESTS_MAILBOX_COMMANDS);
		g_render_mailbox = &mailbox;
	}
	
	~tests_mailbox_fixture_t()
	{
		g_render_mailbox = previous;
	}
};

// Commands used by the tests record the order in which they run.
static u32 g_tests_executed[TESTS_MAILBOX_COMMANDS];
static u32 g_tests_executed_num;

static void
TestsRecordCommand(void *data)
{
	g_tests_executed[g_tests_executed_num++] = *(u32*)data;
}

static void
TestsCommit(reserver_t *reserver, u32 value)
{
	u32 *args = (u32*)RenderMailBoxRequestArgsMemory(reserver, sizeof(u32));
	REQUIRE_NE(args, nullptr);
	*args = value;
	
	render_command_t command;
	command.command = TestsRecordCommand;
	command.user_data = args;
	RenderMailBoxCommitCommand(reserver, &command);
}

static s32
TestsBufferState(u32 idx)
{
	return PlatformAtomicLoad(&g_render_mailbox->buffer_state[idx]);
}

TEST_SUITE_BEGIN("mailbox");

TEST_CASE_FIXTURE(tests_mailbox_fixture_t, "a buffer goes Free -> Writing -> Ready -> Free")
{
	g_tests_executed_num = 0;
	reserver_t reserver = { -1 };
	
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	u32 idx = (u32)reserver.id;
	CHECK_EQ(TestsBufferState(idx), MailboxBufferState_Writing);
	
	TestsCommit(&reserver, 1);
	RenderMailBoxReturnReserver(&reserver);
	CHECK_EQ(reserver.id, -1);
	CHECK_EQ(TestsBufferState(idx), MailboxBufferState_Ready);
	
	RenderMailBoxProcessCommands();
	CHECK_EQ(g_tests_executed_num, 1);
	CHECK_EQ(TestsBufferState(idx), MailboxBufferState_Free);
	CHECK_EQ(mailbox.command_current[idx], 0);
	CHECK_EQ(mailbox.buffer_memory[idx].used, 0);
}

TEST_CASE_FIXTURE(tests_mailbox_fixture_t, "a buffer returned without commands goes straight back to Free")
{
	reserver_t reserver = { -1 };
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	u32 idx = (u32)reserver.id;
	
	RenderMailBoxReturnReserver(&reserver);
	CHECK_EQ(TestsBufferState(idx), MailboxBufferState_Free);
}

TEST_CASE_FIXTURE(tests_mailbox_fixture_t, "only RENDER_COMMAND_BUFFER_NUM buffers can be written at once")
{
	reserver_t reservers[RENDER_COMMAND_BUFFER_NUM];
	for(u32 i = 0; i < RENDER_COMMAND_BUFFER_NUM; ++i)
	{
		reservers[i].id = -1;
		REQUIRE(RenderMailBoxAsignReserver(&reservers[i]));
	}
	
	reserver_t extra = { -1 };
	CHECK_FALSE(RenderMailBoxAsignReserver(&extra));
	CHECK_EQ(extra.id, -1);
	
	// Writing to a reserver without buffer is refused, not a crash.
	CHECK_EQ(RenderMailBoxRequestArgsMemory(&extra, 4), nullptr);
}

TEST_CASE_FIXTURE(tests_mailbox_fixture_t, "the start: the init's commands and two frames' are kept while the render thread has not begun")
{
	g_tests_executed_num = 0;
	for(u32 value = 0;
		value < 3;
		++value)
	{
		reserver_t reserver = { -1 };
		REQUIRE(RenderMailBoxAsignReserver(&reserver));
		TestsCommit(&reserver, value);
		RenderMailBoxReturnReserver(&reserver);
	}
	RenderMailBoxProcessCommands();
	REQUIRE_EQ(g_tests_executed_num, 3u);
	CHECK_EQ(g_tests_executed[0], 0u);
	CHECK_EQ(g_tests_executed[2], 2u);
}

TEST_CASE_FIXTURE(tests_mailbox_fixture_t, "buffers are processed in the order they were filled, not by index")
{
	g_tests_executed_num = 0;
	reserver_t first = { -1 };
	reserver_t second = { -1 };
	
	// first takes buffer 0, second takes buffer 1, but second is published first.
	REQUIRE(RenderMailBoxAsignReserver(&first));
	REQUIRE(RenderMailBoxAsignReserver(&second));
	REQUIRE_LT(first.id, second.id);
	
	TestsCommit(&second, 10);
	TestsCommit(&second, 11);
	RenderMailBoxReturnReserver(&second);
	
	TestsCommit(&first, 20);
	RenderMailBoxReturnReserver(&first);
	
	RenderMailBoxProcessCommands();
	
	REQUIRE_EQ(g_tests_executed_num, 3);
	CHECK_EQ(g_tests_executed[0], 10);
	CHECK_EQ(g_tests_executed[1], 11);
	CHECK_EQ(g_tests_executed[2], 20);
}

TEST_CASE_FIXTURE(tests_mailbox_fixture_t, "only the buffer with the expected sequence is taken, even if others are Ready")
{
	g_tests_executed_num = 0;
	reserver_t frame_n = { -1 };
	reserver_t frame_n1 = { -1 };
	
	// Publish two frames: N (sequence 0) and N+1 (sequence 1).
	REQUIRE(RenderMailBoxAsignReserver(&frame_n));
	TestsCommit(&frame_n, 1);
	RenderMailBoxReturnReserver(&frame_n);
	
	REQUIRE(RenderMailBoxAsignReserver(&frame_n1));
	TestsCommit(&frame_n1, 2);
	RenderMailBoxReturnReserver(&frame_n1);
	
	// The render thread waiting for a sequence that is not Ready yet must take nothing, even if
	// other buffers are Ready. This is what prevents running N+1 before N in the scan race.
	u32 saved_next = mailbox.next_sequence_to_process;
	mailbox.next_sequence_to_process = 5;
	RenderMailBoxProcessCommands();
	CHECK_EQ(g_tests_executed_num, 0);
	
	mailbox.next_sequence_to_process = saved_next;
	RenderMailBoxProcessCommands();
	REQUIRE_EQ(g_tests_executed_num, 2);
	CHECK_EQ(g_tests_executed[0], 1);
	CHECK_EQ(g_tests_executed[1], 2);
}

TEST_CASE_FIXTURE(tests_mailbox_fixture_t, "a full command buffer drops the extra command without corrupting the others")
{
	g_tests_executed_num = 0;
	reserver_t reserver = { -1 };
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	u32 idx = (u32)reserver.id;
	
	for(u32 i = 0; i < TESTS_MAILBOX_COMMANDS; ++i)
	{
		TestsCommit(&reserver, i);
	}
	CHECK_EQ(mailbox.command_current[idx], TESTS_MAILBOX_COMMANDS);
	
	TestsCommit(&reserver, 9999); // dropped (and logged)
	CHECK_EQ(mailbox.command_current[idx], TESTS_MAILBOX_COMMANDS);
	
	RenderMailBoxReturnReserver(&reserver);
	RenderMailBoxProcessCommands();
	
	REQUIRE_EQ(g_tests_executed_num, TESTS_MAILBOX_COMMANDS);
	for(u32 i = 0; i < TESTS_MAILBOX_COMMANDS; ++i)
	{
		CHECK_EQ(g_tests_executed[i], i);
	}
}

///////
/// Stress: one producer (this thread, like the engine thread) and one consumer thread (like the render thread).

#define TESTS_STRESS_FRAMES 20000
#define TESTS_STRESS_COMMANDS_PER_FRAME 7

static volatile s32 g_tests_stress_producer_done;
static u32 g_tests_stress_expected;   // consumer thread only
static u32 g_tests_stress_errors;     // consumer thread only
static u32 g_tests_stress_first_error_expected;
static u32 g_tests_stress_first_error_got;

static void
TestsStressCommand(void *data)
{
	u32 value = *(u32*)data;
	if(value != g_tests_stress_expected)
	{
		if(g_tests_stress_errors == 0)
		{
			g_tests_stress_first_error_expected = g_tests_stress_expected;
			g_tests_stress_first_error_got = value;
		}
		++g_tests_stress_errors;
	}
	g_tests_stress_expected = value + 1;
}

static void
TestsStressConsumerThread(void *data)
{
	for(;;)
	{
		// Read the flag BEFORE processing: if the producer was done, this pass empties the mailbox.
		bool b_done = PlatformAtomicLoad(&g_tests_stress_producer_done) != 0;
		RenderMailBoxProcessCommands();
		if(b_done)
		{
			break;
		}
		TestsSpinPause();
	}
}

static bool
TestsAnyBufferFree()
{
	for(u32 idx = 0; idx < RENDER_COMMAND_BUFFER_NUM; ++idx)
	{
		if(TestsBufferState(idx) == MailboxBufferState_Free)
		{
			return true;
		}
	}
	return false;
}

TEST_CASE_FIXTURE(tests_mailbox_fixture_t, "stress: two threads, every command arrives once and in order")
{
	g_tests_stress_producer_done = 0;
	g_tests_stress_expected = 0;
	g_tests_stress_errors = 0;
	
	mythread_t consumer;
	start_thread(&consumer, &g_memory.threads, STRING_V(&g_memory.threads, "tests_mailbox_consumer"), TestsStressConsumerThread, 0);
	
	u32 next_value = 0;
	for(u32 frame = 0; frame < TESTS_STRESS_FRAMES; ++frame)
	{
		// Only the producer takes buffers and only the consumer frees them: if one is Free it stays Free.
		// Waiting here avoids the "no free command buffer" log the engine prints when it would lose a frame.
		while(!TestsAnyBufferFree())
		{
			TestsSpinPause();
		}
		
		reserver_t reserver = { -1 };
		REQUIRE(RenderMailBoxAsignReserver(&reserver));
		
		for(u32 i = 0; i < TESTS_STRESS_COMMANDS_PER_FRAME; ++i)
		{
			u32 *args = (u32*)RenderMailBoxRequestArgsMemory(&reserver, sizeof(u32));
			*args = next_value++;
			
			render_command_t command;
			command.command = TestsStressCommand;
			command.user_data = args;
			RenderMailBoxCommitCommand(&reserver, &command);
		}
		
		RenderMailBoxReturnReserver(&reserver);
	}
	
	PlatformAtomicExchange(&g_tests_stress_producer_done, 1);
	end_thread(&consumer, true);
	
	if(g_tests_stress_errors)
	{
		MESSAGE("first out of order command: expected " << g_tests_stress_first_error_expected << ", got " << g_tests_stress_first_error_got
				<< " (" << TESTS_STRESS_COMMANDS_PER_FRAME << " commands per frame)");
	}
	CHECK_EQ(g_tests_stress_errors, 0);
	CHECK_EQ(g_tests_stress_expected, next_value);
	CHECK_EQ(next_value, TESTS_STRESS_FRAMES * TESTS_STRESS_COMMANDS_PER_FRAME);
}

TEST_SUITE_END();
