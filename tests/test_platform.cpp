/* platform.h (Windows implementation): timer, precise wait, atomics, events. */

TEST_SUITE_BEGIN("platform");

TEST_CASE("PlatformNow never goes backwards")
{
	TestsInitPlatform();
	
	f64 previous = PlatformNow();
	for(int i = 0; i < 100000; ++i)
	{
		f64 now = PlatformNow();
		REQUIRE(now >= previous);
		previous = now;
	}
}

TEST_CASE("PlatformWaitUntil wakes up on time")
{
	TestsInitPlatform();
	
	// The engine paces frames with this, so precision matters. Windows can preempt the thread at any
	// moment, so a single wait can occasionally be ~1 ms late: we check the statistics, not every wait.
	const int waits = 50;
	f64 overshoot[waits];
	for(int i = 0; i < waits; ++i)
	{
		f64 target = PlatformNow() + 5.0;
		PlatformWaitUntil(target);
		overshoot[i] = PlatformNow() - target;
		
		// Never early.
		CHECK(overshoot[i] >= 0.0);
	}
	
	std::sort(overshoot, overshoot + waits);
	f64 median = overshoot[waits / 2];
	f64 p95 = overshoot[(waits * 95) / 100];
	f64 worst = overshoot[waits - 1];
	MESSAGE("PlatformWaitUntil overshoot (ms): median " << median << ", p95 " << p95 << ", worst " << worst);
	
	CHECK(p95 < 0.5);
	CHECK(worst < 3.0);
}

TEST_CASE("atomics return what platform.h documents")
{
	volatile s32 value = 5;
	
	CHECK_EQ(PlatformAtomicIncrement(&value), 6);
	CHECK_EQ(PlatformAtomicDecrement(&value), 5);
	
	CHECK_EQ(PlatformAtomicExchange(&value, 42), 5);
	CHECK_EQ(PlatformAtomicLoad(&value), 42);
	
	// Succeeds: value == expected.
	CHECK_EQ(PlatformAtomicCompareExchange(&value, 7, 42), 42);
	CHECK_EQ(value, 7);
	
	// Fails: value != expected, value untouched.
	CHECK_EQ(PlatformAtomicCompareExchange(&value, 100, 42), 7);
	CHECK_EQ(value, 7);
}

static volatile s32 g_tests_event_woken;

static void
TestsEventWaiterThread(void *data)
{
	platform_event_t *event = (platform_event_t*)data;
	PlatformEventWait(event);
	PlatformAtomicExchange(&g_tests_event_woken, 1);
}

TEST_CASE("an event signalled from one thread wakes a waiting thread")
{
	TestsInitPlatform();
	
	platform_event_t *event = PlatformEventCreate(&g_memory.permanent);
	g_tests_event_woken = 0;
	
	mythread_t waiter;
	start_thread(&waiter, &g_memory.threads, STRING_V(&g_memory.threads, "tests_event_waiter"), TestsEventWaiterThread, event);
	
	// The waiter must still be sleeping before the signal.
	PlatformSleep(20.0);
	CHECK_EQ(PlatformAtomicLoad(&g_tests_event_woken), 0);
	
	PlatformEventSignal(event);
	end_thread(&waiter, true);
	
	CHECK_EQ(PlatformAtomicLoad(&g_tests_event_woken), 1);
}

TEST_SUITE_END();
