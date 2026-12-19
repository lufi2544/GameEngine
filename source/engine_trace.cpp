/* date = December 19th 2026 */

/* engine_trace.h. */

global_f b32
EngineStartTrace(engine_t *engine, char *path)
{
	engine_trace_t *trace = &engine->trace;
	trace->path[0] = 0;
	if(path)
	{
		if(cstr_size(path) >= TRACE_PATH_MAX)
		{
			LOG(LogTrace, Error, "Not recording: the path is too long");
			++trace->failed_count;
			return false;
		}
		text_format(trace->path, sizeof(trace->path), "%s", path);
	}
	if(!StartTrace())
	{
		++trace->failed_count;
		return false;
	}
	++trace->started_count;
	LOG(LogTrace, Log, "Recording telemetry (F9 stops)");
	return true;
}

global_f b32
EngineStopTrace(engine_t *engine)
{
	engine_trace_t *trace = &engine->trace;
	if(!StopTrace())
	{
		return false;
	}
	trace->b_was_full = g_trace.b_full;
	if(trace->b_was_full)
	{
		LOG(LogTrace, Warning, "No more room for telemetry: it stopped by itself");
	}

	if(!trace->path[0])
	{
		// trace_NNN.trace, the first number that is not taken.
		PlatformCreateDirectory(TRACE_FOLDER);
		b32 b_free = false;
		for(u32 number = 0;
			!b_free && (number < 1000);
			++number)
		{
			text_format(trace->path, sizeof(trace->path), "%s/trace_%03u%s", TRACE_FOLDER, number, TRACE_FILE_EXTENSION);
			b_free = !PlatformFileExists(trace->path);
		}
		if(!b_free)
		{
			LOG(LogTrace, Error, "Trace NOT saved: there are already 1000 in %s", TRACE_FOLDER);
			++trace->failed_count;
			return false;
		}
	}
	if(!TraceFileWrite(trace->path))
	{
		++trace->failed_count;
		return false;
	}
	text_format(trace->saved_path, sizeof(trace->saved_path), "%s", trace->path);
	++trace->saved_count;
	LOG(LogTrace, Log, "Trace saved: %s", trace->saved_path);
	return true;
}

global_f void
EngineTraceCounters(engine_t *engine)
{
	if(!g_trace.recording)
	{
		return;
	}
	TRACE_COUNTER(Actors, ActorManagerLiveCount(SUBSYSTEM(&engine->shared_data, ActorManager)));
	TRACE_COUNTER(Memory game KB, (SUBSYSTEM(&engine->shared_data, GameModule)->memory.permanent.used + SUBSYSTEM(&engine->shared_data, GameModule)->memory.transient.used) / Kilobyte(1));
	for(u32 idx = 0;
		idx < g_engine_memory.count;
		++idx)
	{
		memory_sandbox_desc_t *sandbox = &g_engine_memory.table[idx];
		if(sandbox->trace_name)
		{
			TraceCounter(sandbox->trace_name, sandbox->trace_text, EngineMemoryTaken(idx) / Kilobyte(1));
		}
	}
}
