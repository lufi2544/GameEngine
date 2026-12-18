/* date = December 18th 2026 */

global_f b32
TraceFileWrite(char *path)
{
	char temp_path[PLATFORM_MAX_PATH];
	if(cstr_size(path) + sizeof(".tmp") > sizeof(temp_path))
	{
		LOG(LogTrace, Error, "Trace NOT saved: the path is too long");
		return false;
	}
	text_format(temp_path, sizeof(temp_path), (char*)"%s.tmp", path);

	// What each thread has, once: a TRACE that was ending when the recording stopped may still add one.
	trace_file_thread_t threads[TRACE_MAX_THREADS] = {};
	trace_event_t *events[TRACE_MAX_THREADS] = {};
	trace_file_header_t header = {};
	header.magic = TRACE_FILE_MAGIC;
	header.version = TRACE_FILE_VERSION;
	header.platform = PlatformCurrent();
	header.cpu_frequency = g_trace.cpu_frequency;
	header.begin = g_trace.begin_cpu;
	header.end = g_trace.end_cpu;
	header.b_release = BUILD_RELEASE;
	header.event_size = sizeof(trace_event_t);
	for(u32 idx = 0;
		idx < TRACE_MAX_THREADS;
		++idx)
	{
		trace_event_t *thread_events = 0;
		u32 count = TraceThreadEvents(&g_trace.threads[idx], &thread_events);
		if(count == 0)
		{
			continue;
		}
		trace_file_thread_t *thread = &threads[header.thread_count];
		bytes_copy(thread->name, g_trace.threads[idx].name, TRACE_THREAD_NAME_MAX);
		thread->event_count = count;
		events[header.thread_count] = thread_events;
		++header.thread_count;
		if(thread_events[count - 1].end > header.end)
		{
			header.end = thread_events[count - 1].end;
		}
		for(u32 event_idx = 0;
			event_idx < count;
			++event_idx)
		{
			if(thread_events[event_idx].begin < header.begin)
			{
				header.begin = thread_events[event_idx].begin;
			}
		}
	}
	for(u32 idx = 0;
		idx < TRACE_MAX_NAMES;
		++idx)
	{
		header.name_count += g_trace.names[idx] ? 1 : 0;
	}

	platform_append_file_t file;
	if(!PlatformAppendFileOpen(temp_path, &file))
	{
		LOG(LogTrace, Error, "Trace NOT saved: %s cannot be opened", temp_path);
		return false;
	}
	b32 b_ok = PlatformAppendFileWrite(&file, &header, sizeof(header));
	u32 names_written = 0;
	for(u32 idx = 0;
		b_ok && (idx < TRACE_MAX_NAMES) && (names_written < header.name_count);
		++idx)
	{
		if(g_trace.names[idx])
		{
			trace_file_name_t name = {};
			name.index = idx;
			text_format(name.text, sizeof(name.text), (char*)"%s", g_trace.names[idx]);
			b_ok = PlatformAppendFileWrite(&file, &name, sizeof(name));
			++names_written;
		}
	}
	if(b_ok && (header.thread_count > 0))
	{
		b_ok = PlatformAppendFileWrite(&file, threads, sizeof(trace_file_thread_t) * header.thread_count);
	}
	for(u32 idx = 0;
		b_ok && (idx < header.thread_count);
		++idx)
	{
		b_ok = PlatformAppendFileWrite(&file, events[idx], (u32)sizeof(trace_event_t) * threads[idx].event_count);
	}
	PlatformAppendFileClose(&file);

	// Only a whole one gets the name.
	if(!b_ok || !PlatformRenameFile(temp_path, path))
	{
		LOG(LogTrace, Error, "Trace NOT saved: %s could not be written (disk full?)", path);
		PlatformDeleteFile(temp_path);
		return false;
	}
	return true;
}

/** The next piece of the file, 0 if it does not have that many bytes left. */
internal_f void*
TraceFileTake(buffer_t *file, u64 *at, u64 size)
{
	if(size > file->size - *at)
	{
		return 0;
	}
	void *result = file->data + *at;
	*at += size;
	return result;
}

internal_f b32
TraceFileEndsWith0(char *text, u32 capacity)
{
	for(u32 idx = 0;
		idx < capacity;
		++idx)
	{
		if(text[idx] == 0)
		{
			return true;
		}
	}
	return false;
}

/** 0 if all is right, or what is wrong. */
internal_f char*
TraceFileParse(buffer_t file, trace_file_t *out)
{
	char *cut = (char*)"the file is cut";
	u64 at = 0;
	trace_file_header_t *header = (trace_file_header_t*)TraceFileTake(&file, &at, sizeof(trace_file_header_t));
	if(!header || (header->magic != TRACE_FILE_MAGIC))
	{
		return (char*)"it is not a trace";
	}
	if((header->version < TRACE_FILE_OLDEST) || (header->version > TRACE_FILE_VERSION) || (header->event_size != sizeof(trace_event_t)))
	{
		return (char*)"it is of another version: record it again";
	}
	if((header->cpu_frequency == 0) || (header->end < header->begin) || (header->name_count > TRACE_MAX_NAMES) ||
	   (header->thread_count > TRACE_MAX_THREADS))
	{
		return (char*)"its header is broken";
	}
	out->header = header;

	for(u32 idx = 0;
		idx < header->name_count;
		++idx)
	{
		trace_file_name_t *name = (trace_file_name_t*)TraceFileTake(&file, &at, sizeof(trace_file_name_t));
		if(!name)
		{
			return cut;
		}
		if((name->index >= TRACE_MAX_NAMES) || out->names[name->index] || !TraceFileEndsWith0(name->text, TRACE_NAME_MAX))
		{
			return (char*)"its names are broken";
		}
		out->names[name->index] = name->text;
	}

	out->threads = (trace_file_thread_t*)TraceFileTake(&file, &at, sizeof(trace_file_thread_t) * header->thread_count);
	if(!out->threads)
	{
		return cut;
	}
	for(u32 thread = 0;
		thread < header->thread_count;
		++thread)
	{
		if(!TraceFileEndsWith0(out->threads[thread].name, TRACE_THREAD_NAME_MAX))
		{
			return (char*)"its threads are broken";
		}
		u32 count = out->threads[thread].event_count;
		trace_event_t *events = (trace_event_t*)TraceFileTake(&file, &at, (u64)count * sizeof(trace_event_t));
		if(!events)
		{
			return cut;
		}
		u64 last_end = header->begin;
		for(u32 idx = 0;
			idx < count;
			++idx)
		{
			trace_event_t *event = &events[idx];
			if((event->name >= TRACE_MAX_NAMES) || !out->names[event->name] || (event->kind >= TraceKind_Num) ||
			   (event->begin < header->begin) || (event->end < event->begin) || (event->end < last_end) ||
			   (event->end > header->end))
			{
				return (char*)"its events are broken";
			}
			last_end = event->end;
		}
		out->events[thread] = events;
	}
	if(at != file.size)
	{
		return (char*)"it has more than it says";
	}
	return 0;
}

global_f b32
TraceFileRead(arena_t *arena, char *path, trace_file_t *out, char **reason)
{
	*out = {};
	u64 used_before = arena->used;
	buffer_t file = {};
	if(!PlatformReadFile(arena, path, &file))
	{
		*reason = (char*)"it could not be read";
		return false;
	}
	*reason = TraceFileParse(file, out);
	if(*reason)
	{
		*out = {};
		arena->used = used_before;
		return false;
	}
	return true;
}
