/* date = December 20th 2026 */

/* event_manager.h: events, their listeners, broadcast. A manager of its own (static: ~110 KB), nothing of the engine's. */

TEST_SUITE_BEGIN("events");

struct tests_event_log_t
{
	u32 calls[32]; // the tag of each listener called, in order
	u32 count;
	void *payload; // what the last one got
};

struct tests_event_listener_t
{
	tests_event_log_t *log;
	u32 tag;
	// What it does when called, to test changes in the middle of a broadcast.
	event_manager_t *event_manager;
	event_handle_t unbind;   // this one goes
	u32 bind_event;          // a listener is bound to this event
	tests_event_listener_t *bound;
	u32 destroy_event;       // this event is destroyed
};

internal_f void
TestsEventCallback(void *context, void *payload)
{
	tests_event_listener_t *listener = (tests_event_listener_t*)context;
	tests_event_log_t *log = listener->log;
	if(log->count < ArrayCount(log->calls))
	{
		log->calls[log->count++] = listener->tag;
	}
	log->payload = payload;
	if(listener->unbind.value)
	{
		EventManagerUnbind(listener->event_manager, listener->unbind);
	}
	if(listener->bind_event)
	{
		EventManagerBind(listener->event_manager, listener->bind_event, TestsEventCallback, listener->bound, EventOwner_Engine);
		listener->bind_event = 0;
	}
	if(listener->destroy_event)
	{
		EventManagerDestroyEvent(listener->event_manager, listener->destroy_event);
	}
}

struct tests_events_t
{
	event_manager_t *event_manager;
	tests_event_log_t log;
	tests_event_listener_t listeners[EVENT_MAX_LISTENERS + 1];

	tests_events_t()
	{
		static event_manager_t static_events;
		event_manager = &static_events;
		*event_manager = {};
		REQUIRE(EventManagerInit(event_manager, 0, 0));
		log = {};
		for(u32 idx = 0;
			idx < ArrayCount(listeners);
			++idx)
		{
			listeners[idx] = {};
			listeners[idx].log = &log;
			listeners[idx].tag = idx + 1;
			listeners[idx].event_manager = event_manager;
		}
	}

	event_handle_t Bind(u32 event, u32 listener, u32 owner = EventOwner_Engine)
	{
		return EventManagerBind(event_manager, event, TestsEventCallback, &listeners[listener], owner);
	}
};

TEST_CASE_FIXTURE(tests_events_t, "a broadcast calls every listener of its event, in order, with its context and the payload")
{
	u32 jump = EventManagerCreateEvent(event_manager, (char*)"jump", EventOwner_Engine);
	u32 shoot = EventManagerCreateEvent(event_manager, (char*)"shoot", EventOwner_Engine);
	REQUIRE(jump != 0);
	REQUIRE(shoot != 0);
	CHECK(jump != shoot);
	REQUIRE(Bind(jump, 0).value != 0);
	REQUIRE(Bind(jump, 1).value != 0);
	REQUIRE(Bind(shoot, 2).value != 0);
	CHECK_EQ(EventManagerListenerCount(event_manager, jump), 2u);

	u32 payload = 7;
	EventManagerBroadcast(event_manager, jump, &payload);
	REQUIRE_EQ(log.count, 2u);
	CHECK_EQ(log.calls[0], 1u);
	CHECK_EQ(log.calls[1], 2u);
	CHECK(log.payload == &payload);
	EventManagerBroadcast(event_manager, shoot, 0);
	REQUIRE_EQ(log.count, 3u);
	CHECK_EQ(log.calls[2], 3u);
}

TEST_CASE_FIXTURE(tests_events_t, "unbinding: that one is not called any more, and an old handle names nobody")
{
	u32 jump = EventManagerCreateEvent(event_manager, (char*)"jump", EventOwner_Engine);
	event_handle_t first = Bind(jump, 0);
	Bind(jump, 1);
	CHECK(EventManagerUnbind(event_manager, first));
	CHECK_FALSE(EventManagerUnbind(event_manager, first)); // twice: nothing
	event_handle_t again = Bind(jump, 2);           // takes the slot of the first one
	CHECK(again.value != first.value);
	CHECK_FALSE(EventManagerUnbind(event_manager, first)); // still nothing: the new one stays
	EventManagerBroadcast(event_manager, jump, 0);
	REQUIRE_EQ(log.count, 2u);
	CHECK_EQ(log.calls[0], 3u); // in slot order: the hole was filled
	CHECK_EQ(log.calls[1], 2u);
	CHECK_FALSE(EventManagerUnbind(event_manager, EVENT_HANDLE_NONE));
}

TEST_CASE_FIXTURE(tests_events_t, "full: no more listeners on an event, no more events; nothing breaks")
{
	u32 jump = EventManagerCreateEvent(event_manager, (char*)"jump", EventOwner_Engine);
	for(u32 idx = 0;
		idx < EVENT_MAX_LISTENERS;
		++idx)
	{
		REQUIRE(Bind(jump, idx).value != 0);
	}
	CHECK_EQ(Bind(jump, EVENT_MAX_LISTENERS).value, 0u);
	CHECK_EQ(EventManagerBind(event_manager, 0, TestsEventCallback, 0, EventOwner_Engine).value, 0u); // no event
	CHECK_EQ(EventManagerBind(event_manager, jump, 0, 0, EventOwner_Engine).value, 0u);               // no function

	for(u32 idx = 1;
		idx < EVENT_MANAGER_MAX_EVENTS;
		++idx)
	{
		REQUIRE(EventManagerCreateEvent(event_manager, (char*)"filler", EventOwner_Engine) != 0);
	}
	CHECK_EQ(EventManagerCreateEvent(event_manager, (char*)"one too many", EventOwner_Engine), 0u);
	EventManagerBroadcast(event_manager, 0, 0); // a number that is no event
	CHECK_EQ(log.count, 0u);
}

TEST_CASE_FIXTURE(tests_events_t, "in the middle of a broadcast: one unbound is not called, one bound waits for the next broadcast")
{
	u32 jump = EventManagerCreateEvent(event_manager, (char*)"jump", EventOwner_Engine);
	Bind(jump, 0);
	event_handle_t second = Bind(jump, 1);
	Bind(jump, 2);
	listeners[0].unbind = second;     // the first one takes the second one away
	listeners[2].bind_event = jump;   // the third one binds a fourth
	listeners[2].bound = &listeners[3];
	EventManagerBroadcast(event_manager, jump, 0);
	REQUIRE_EQ(log.count, 2u);
	CHECK_EQ(log.calls[0], 1u);
	CHECK_EQ(log.calls[1], 3u);

	log.count = 0;
	listeners[0].unbind = EVENT_HANDLE_NONE;
	EventManagerBroadcast(event_manager, jump, 0); // the fourth took the second one's slot
	REQUIRE_EQ(log.count, 3u);
	CHECK_EQ(log.calls[0], 1u);
	CHECK_EQ(log.calls[1], 4u);
	CHECK_EQ(log.calls[2], 3u);
}

TEST_CASE_FIXTURE(tests_events_t, "destroying an event: its listeners go, its number and their handles name nobody, also from inside a broadcast")
{
	u32 jump = EventManagerCreateEvent(event_manager, (char*)"jump", EventOwner_Engine);
	event_handle_t handle = Bind(jump, 0);
	EventManagerDestroyEvent(event_manager, jump);
	CHECK_FALSE(EventManagerUnbind(event_manager, handle));
	CHECK_EQ(EventManagerListenerCount(event_manager, jump), 0u);
	u32 again = EventManagerCreateEvent(event_manager, (char*)"jump again", EventOwner_Engine); // the same slot, another number
	CHECK(again != jump);
	CHECK_EQ(Bind(jump, 1).value, 0u);
	EventManagerBroadcast(event_manager, jump, 0);
	CHECK_EQ(log.count, 0u);

	Bind(again, 1);
	Bind(again, 2);
	listeners[1].destroy_event = again; // the first one destroys it: the second one is not called
	EventManagerBroadcast(event_manager, again, 0);
	REQUIRE_EQ(log.count, 1u);
	CHECK_EQ(log.calls[0], 2u);
}

TEST_CASE_FIXTURE(tests_events_t, "the listeners of an owner go together, from every event; the others stay")
{
	u32 jump = EventManagerCreateEvent(event_manager, (char*)"jump", EventOwner_Engine);
	u32 shoot = EventManagerCreateEvent(event_manager, (char*)"shoot", EventOwner_Engine);
	Bind(jump, 0, EventOwner_Game);
	Bind(jump, 1, EventOwner_Engine);
	Bind(shoot, 2, EventOwner_Game);
	CHECK_EQ(EventManagerUnbindOwner(event_manager, EventOwner_Game), 2u);
	EventManagerBroadcast(event_manager, jump, 0);
	EventManagerBroadcast(event_manager, shoot, 0);
	REQUIRE_EQ(log.count, 1u);
	CHECK_EQ(log.calls[0], 2u);
}

TEST_CASE_FIXTURE(tests_events_t, "the events of an owner go together, with whoever listens to them")
{
	u32 jump = EventManagerCreateEvent(event_manager, (char*)"jump", EventOwner_Engine);
	u32 happened = EventManagerCreateEvent(event_manager, (char*)"happened", EventOwner_Game);
	Bind(jump, 0, EventOwner_Engine);
	Bind(happened, 1, EventOwner_Engine);
	CHECK_EQ(EventManagerDestroyOwner(event_manager, EventOwner_Game), 1u);
	EventManagerBroadcast(event_manager, happened, 0);
	EventManagerBroadcast(event_manager, jump, 0);
	REQUIRE_EQ(log.count, 1u);
	CHECK_EQ(log.calls[0], 1u);
}

TEST_SUITE_END();
