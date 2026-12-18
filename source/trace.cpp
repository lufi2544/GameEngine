/* date = December 18th 2026 */

global_f void
TraceInit(arena_t *arena)
{
	g_trace.b_ready = false;
	u64 available = (arena->size - arena->used) / (sizeof(trace_event_t) * TRACE_MAX_THREADS);
	g_trace.events_per_thread = (available < TRACE_EVENTS_PER_THREAD) ? (u32)available : TRACE_EVENTS_PER_THREAD;
	if(g_trace.events_per_thread == 0)
	{
		LOG(LogTrace, Error, "No memory for the telemetry: nothing can be recorded");
		return;
	}
	for(u32 idx = 0;
		idx < TRACE_MAX_THREADS;
		++idx)
	{
		g_trace.threads[idx].events = push_array(arena, g_trace.events_per_thread, trace_event_t);
	}
	g_trace.b_ready = true;
}

/** The calling thread's place, its own from the first time. 0 if there are more threads than places. */
internal_f trace_thread_t*
TraceThisThread()
{
	u32 id = PlatformThreadId();
	for(u32 idx = 0;
		idx < TRACE_MAX_THREADS;
		++idx)
	{
		if(g_trace.threads[idx].id == id)
		{
			return &g_trace.threads[idx];
		}
	}

	// Only this thread can add this id, so nobody else is adding it now.
	if(PlatformAtomicLoad(&g_trace.thread_count) >= TRACE_MAX_THREADS)
	{
		return 0;
	}
	u32 place = (u32)PlatformAtomicIncrement(&g_trace.thread_count) - 1;
	if(place >= TRACE_MAX_THREADS)
	{
		PlatformAtomicDecrement(&g_trace.thread_count);
		LOG(LogTrace, Warning, "More than %u threads: the rest is not in the trace", (u32)TRACE_MAX_THREADS);
		return 0;
	}
	trace_thread_t *thread = &g_trace.threads[place];
	text_format(thread->name, sizeof(thread->name), (char*)"Thread %u", place);
	PlatformStoreRelease(&thread->id, id);
	return thread;
}

global_f void
TraceNameThread(char *name)
{
	trace_thread_t *thread = TraceThisThread();
	if(thread)
	{
		text_format(thread->name, sizeof(thread->name), (char*)"%s", name);
	}
}

global_f b32
StartTrace()
{
	if(g_trace.recording)
	{
		return false;
	}
	if(!g_trace.b_ready)
	{
		LOG(LogTrace, Error, "The telemetry has no memory: not recording");
		return false;
	}
	g_trace.b_full = false;
	++g_trace.last_session;
	g_trace.begin_os = PlatformOSTimer();
	g_trace.begin_cpu = PlatformCPUTimer();
	PlatformStoreRelease(&g_trace.recording, g_trace.last_session);
	return true;
}

global_f b32
StopTrace()
{
	if(!g_trace.recording)
	{
		return false;
	}
	PlatformStoreRelease(&g_trace.recording, 0);

	// How many CPU ticks went by while the OS's clock, whose speed is known, went from one end to the other. At least a
	// millisecond of it: in less, its steps (100 ns) would be seen. Multiplied before dividing: the other way round
	// the division loses the decimals.
	u64 os_frequency = PlatformOSTimerFrequency();
	u64 end_os = PlatformOSTimer();
	while((end_os - g_trace.begin_os) < (os_frequency / 1000))
	{
		end_os = PlatformOSTimer();
	}
	g_trace.end_cpu = PlatformCPUTimer();
	g_trace.cpu_frequency = (u64)((f64)os_frequency * (f64)(g_trace.end_cpu - g_trace.begin_cpu) /
	                              (f64)(end_os - g_trace.begin_os));
	return true;
}

global_f u32
TraceThreadEvents(trace_thread_t *thread, trace_event_t **out_events)
{
	*out_events = thread->events;
	// In this order: a thread that empties its buffer writes the count first and the session after.
	if((PlatformLoadAcquire(&thread->session) != g_trace.last_session) || (g_trace.last_session == 0))
	{
		return 0;
	}
	return PlatformLoadAcquire(&thread->event_count);
}

global_f void
TraceForgetGameNames()
{
	for(u32 idx = TRACE_GAME_FIRST_NAME;
		idx < TRACE_MAX_NAMES;
		++idx)
	{
		g_trace.names[idx] = 0;
	}
}

global_f void
TraceBegin(trace_scope_data_t *scope, u32 name, char *text, u64 value, u32 kind)
{
	scope->thread = 0;
	u32 session = g_trace.recording;
	if((session == 0) || (name >= TRACE_MAX_NAMES))
	{
		return;
	}
	trace_thread_t *thread = TraceThisThread();
	if(!thread)
	{
		return;
	}
	if(thread->session != session)
	{
		// First TRACE of this thread in this recording.
		PlatformStoreRelease(&thread->event_count, 0);
		thread->depth = 0;
		PlatformStoreRelease(&thread->session, session);
	}
	if(!g_trace.names[name])
	{
		if(name >= TRACE_GAME_FIRST_NAME)
		{
			char *copy = g_trace.game_names[name - TRACE_GAME_FIRST_NAME];
			text_format(copy, TRACE_NAME_MAX, (char*)"%s", text);
			text = copy;
		}
		g_trace.names[name] = text;
	}

	scope->session = session;
	scope->value = (value > 0xFFFFFFFF) ? 0xFFFFFFFF : (u32)value;
	scope->name = (u16)name;
	scope->kind = (u8)kind;
	scope->depth = (u8)((thread->depth > 255) ? 255 : thread->depth);
	++thread->depth;
	scope->thread = thread;
	scope->begin = PlatformCPUTimer(); // last: what is above is not the function's time
}

global_f void
TraceEnd(trace_scope_data_t *scope)
{
	u64 end = PlatformCPUTimer(); // first
	trace_thread_t *thread = scope->thread;
	if(thread->session != scope->session)
	{
		return; // of a recording that is over: the buffer already has the next one
	}
	--thread->depth;
	if(g_trace.recording != scope->session)
	{
		return;
	}

	u32 count = thread->event_count;
	if(count >= g_trace.events_per_thread)
	{
		g_trace.b_full = true;
		return;
	}
	// The CPU may read its clock a few ticks out of order: in the file nothing ends before it begins, nor before the
	// one that ended before it.
	u64 least = scope->begin;
	if((count > 0) && (thread->events[count - 1].end > least))
	{
		least = thread->events[count - 1].end;
	}
	end = (end < least) ? least : end;

	trace_event_t *event = &thread->events[count];
	event->begin = scope->begin;
	event->end = end;
	event->value = scope->value;
	event->name = scope->name;
	event->depth = scope->depth;
	event->kind = scope->kind;
	PlatformStoreRelease(&thread->event_count, count + 1);
}
