/* memory_manager.h: sandboxes, the engine's and a table's of its own. */

TEST_SUITE_BEGIN("memory");

enum enum_tests_sandbox
{
	TestsSandbox_Small,
	TestsSandbox_Big,

	TestsSandbox_Num
};

static memory_sandbox_desc_t g_tests_sandboxes[] =
{
	{ TestsSandbox_Small, Kilobyte(4)  },
	{ TestsSandbox_Big,   Kilobyte(64) },
};

/** A parent of this size from the start of a scratch: push_arena cuts from the end and never gives it back, the scratch
 * only puts `used` back. */
static arena_t
TestsMemoryParent(arena_t *scratch_arena, u64 size)
{
	arena_t parent = {};
	parent.data = (u8*)push_size(scratch_arena, size);
	parent.size = size;
	return parent;
}

TEST_CASE("every engine sandbox gets the size of k_memory_sandboxes")
{
	TestsInitEngineMemory();

	for(u32 idx = 0;
		idx < ArrayCount(k_memory_sandboxes);
		++idx)
	{
		memory_sandbox_desc_t *desc = (memory_sandbox_desc_t*)&k_memory_sandboxes[idx];
		arena_t *arena = EngineRequestMemory(desc->type);

		REQUIRE_NE(arena, nullptr);
		CHECK_NE(arena->data, nullptr);
		CHECK_EQ(arena->size, desc->size);
	}
}

TEST_CASE("engine sandboxes live inside the arena they were carved from and do not overlap")
{
	TestsInitEngineMemory();

	u8 *begin = g_tests_engine_memory.data;
	u8 *end = begin + g_tests_engine_memory_original_size;

	for(u32 a = 0;
		a < enum_memory_sandbox_num;
		++a)
	{
		arena_t *arena_a = EngineRequestMemory(a);
		CHECK(arena_a->data >= begin);
		CHECK(arena_a->data + arena_a->size <= end);

		for(u32 b = a + 1;
			b < enum_memory_sandbox_num;
			++b)
		{
			arena_t *arena_b = EngineRequestMemory(b);
			bool b_overlap = arena_a->data < arena_b->data + arena_b->size && arena_b->data < arena_a->data + arena_a->size;
			CHECK_FALSE(b_overlap);
		}
	}
}

TEST_CASE("every engine sandbox is a counter of the telemetry, but the game's and the trace's")
{
	for(u32 idx = 0;
		idx < ArrayCount(k_memory_sandboxes);
		++idx)
	{
		memory_sandbox_desc_t *desc = (memory_sandbox_desc_t*)&k_memory_sandboxes[idx];
		b32 b_counted = (desc->type != enum_memory_sandbox_game) && (desc->type != enum_memory_sandbox_trace);
		CHECK_EQ(desc->trace_name != 0, b_counted);
		CHECK_EQ(desc->trace_text != 0, b_counted);
	}
}

TEST_CASE("requesting the _num sandbox returns null")
{
	TestsInitEngineMemory();
	CHECK_EQ(EngineRequestMemory(enum_memory_sandbox_num), nullptr);
}

TEST_CASE("a table of its own: each id gets its size, inside the parent, and what it needs is exact")
{
	u64 needed = MemoryManagerSizeFor(g_tests_sandboxes, TestsSandbox_Num);
	CHECK_EQ(needed, (u64)(Kilobyte(4) + Kilobyte(64) + 1));

	SCRATCH_ARENA(&g_memory.transient);
	arena_t parent = TestsMemoryParent(temp_arena, needed);
	memory_manager_t manager;
	REQUIRE(MemoryManagerInit(&manager, &parent, g_tests_sandboxes, TestsSandbox_Num));

	arena_t *small = MemoryManagerRequest(&manager, TestsSandbox_Small);
	arena_t *big = MemoryManagerRequest(&manager, TestsSandbox_Big);
	REQUIRE_NE(small, nullptr);
	REQUIRE_NE(big, nullptr);
	CHECK_EQ(small->size, (u64)Kilobyte(4));
	CHECK_EQ(big->size, (u64)Kilobyte(64));
	CHECK_EQ(MemoryManagerRequest(&manager, TestsSandbox_Num), nullptr);

	push_size(small, 100);
	CHECK_EQ(MemoryManagerTaken(&manager, TestsSandbox_Small), 100u);
	CHECK_EQ(MemoryManagerTaken(&manager, TestsSandbox_Big), 0u);
}

TEST_CASE("a table out of id order, or one that does not fit, gives no sandboxes")
{
	SCRATCH_ARENA(&g_memory.transient);
	memory_manager_t manager;

	memory_sandbox_desc_t swapped[] =
	{
		{ TestsSandbox_Big,   Kilobyte(64) },
		{ TestsSandbox_Small, Kilobyte(4)  },
	};
	arena_t parent = TestsMemoryParent(temp_arena, Megabyte(1));
	CHECK_FALSE(MemoryManagerInit(&manager, &parent, swapped, TestsSandbox_Num));
	CHECK_EQ(MemoryManagerRequest(&manager, TestsSandbox_Small), nullptr);

	// One byte short: push_arena never gives the last byte of its parent.
	arena_t short_parent = TestsMemoryParent(temp_arena, MemoryManagerSizeFor(g_tests_sandboxes, TestsSandbox_Num) - 1);
	CHECK_FALSE(MemoryManagerInit(&manager, &short_parent, g_tests_sandboxes, TestsSandbox_Num));
	CHECK_EQ(MemoryManagerRequest(&manager, TestsSandbox_Big), nullptr);
	CHECK_EQ(short_parent.used, 0u);
}

TEST_CASE("every tool's table fits in what its process gives the editor sandbox")
{
	for(u32 tool = EditorTool_None + 1;
		tool < EditorTool_Num;
		++tool)
	{
		editor_tool_desc_t *desc = EditorToolDesc(tool);
		REQUIRE_NE(desc, nullptr);
		u64 size = MemoryManagerSizeFor(desc->sandboxes, desc->sandbox_count);
		CHECK_LE(size, (u64)0xFFFFFFFFu); // the size of a sandbox is a u32

		SCRATCH_ARENA(&g_memory.transient);
		arena_t editor_sandbox = TestsMemoryParent(temp_arena, size);
		memory_manager_t manager;
		CHECK(MemoryManagerInit(&manager, &editor_sandbox, desc->sandboxes, desc->sandbox_count));
	}
}

TEST_SUITE_END();
