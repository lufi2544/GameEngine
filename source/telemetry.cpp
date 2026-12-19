/* date = December 18th 2026 */

#if WITH_EDITOR

#define TELEMETRY_MARGIN        8.0f
#define TELEMETRY_TOP           104.0f // the panel with the file
#define TELEMETRY_GRAPH_HEIGHT  96.0f
#define TELEMETRY_TABLE_SHARE   0.34f  // of the window
#define TELEMETRY_LABEL_WIDTH   64.0f  // the thread's name, left of its block
#define TELEMETRY_RULER_HEIGHT  20.0f
#define TELEMETRY_ROW_HEIGHT    20.0f
#define TELEMETRY_COUNTERS_WIDTH 300.0f
#define TELEMETRY_THREAD_GAP    10.0f
#define TELEMETRY_BAR_MIN_WIDTH 3.0f   // of a frame in the graph. With more frames than room, each bar is several

#define TELEMETRY_BUDGET_MS     (1000.0 / 60.0) // of a frame at 60 FPS
#define TELEMETRY_SPIKE_TIMES   2               // a spike works this many times the median...
#define TELEMETRY_SPIKE_MIN_MS  1.0             // ...and at least this: 0.2 ms after 0.1 is nothing

#define TELEMETRY_COLOR_WAIT    UI_COLOR(58, 60, 70, 255)
#define TELEMETRY_COLOR_FRAME   UI_COLOR(84, 88, 104, 255)
#define TELEMETRY_COLOR_WORK    UI_COLOR(86, 156, 214, 255)
#define TELEMETRY_COLOR_LATE    UI_COLOR(214, 92, 84, 255)
#define TELEMETRY_COLOR_GPU     UI_COLOR(112, 200, 120, 255)
#define TELEMETRY_COLOR_MARKED  UI_COLOR(255, 140, 0, 255)
#define TELEMETRY_COLOR_LINE    UI_COLOR(255, 255, 255, 36)

static const ui_color_t k_telemetry_colors[] =
{
	UI_COLOR(70, 116, 168, 255),
	UI_COLOR(88, 138, 92, 255),
	UI_COLOR(156, 106, 64, 255),
	UI_COLOR(122, 92, 160, 255),
	UI_COLOR(54, 134, 138, 255),
	UI_COLOR(166, 84, 106, 255),
	UI_COLOR(132, 128, 62, 255),
	UI_COLOR(96, 100, 176, 255),
};

struct telemetry_sort_desc_t
{
	u32 sort;
	char *button;
};

static const telemetry_sort_desc_t k_telemetry_sorts[] =
{
	{ TelemetrySort_Own,   "Own"   },
	{ TelemetrySort_Total, "Total" },
	{ TelemetrySort_Max,   "Max"   },
	{ TelemetrySort_Calls, "Calls" },
};
static_assert((ArrayCount(k_telemetry_sorts)) == TelemetrySort_Num, "Every way to sort has its button");

static const char *k_telemetry_platforms[] = { "?", "Windows", "macOS", "Linux" }; // enum_platform

/** What is drawn inside a box knows only the box (ui_box_draw_t): the tool it belongs to. There is one. */
global telemetry_t *g_telemetry_drawn;

global_f void
TelemetryInit(telemetry_t *telemetry, arena_t *memory, arena_t *file_memory, arena_t *scratch_arena)
{
	*telemetry = {};
	telemetry->file_memory = file_memory;
	telemetry->scratch = scratch_arena;
	telemetry->frames = push_array(memory, TELEMETRY_MAX_FRAMES, telemetry_frame_t);
	telemetry->series = push_array(memory, TELEMETRY_MAX_FRAMES, u64);
	telemetry->hover_frame = TELEMETRY_NO_FRAME;
}

global_f f64
TelemetryMs(telemetry_t *telemetry, u64 ticks)
{
	return telemetry->b_loaded ? (1000.0 * (f64)ticks / (f64)telemetry->trace.header->cpu_frequency) : 0.0;
}

global_f void
TelemetryFindFiles(telemetry_t *telemetry, char *folder)
{
	telemetry->file_count = 0;
	SCRATCH_ARENA(telemetry->scratch);
	platform_directory_list_t list = {};
	if(!PlatformListDirectory(temp_arena, folder, &list))
	{
		return; // nobody has recorded yet
	}
	u32 extension_length = cstr_size(TRACE_FILE_EXTENSION);
	for(u32 idx = 0;
		idx < list.count;
		++idx)
	{
		char *name = list.entries[idx].name;
		u32 length = cstr_size(name);
		if(list.entries[idx].b_directory || (length <= extension_length) || (length >= TELEMETRY_FILE_NAME_MAX) ||
		   !bytes_compare(name + length - extension_length, (void*)TRACE_FILE_EXTENSION, extension_length))
		{
			continue;
		}
		char path[PLATFORM_MAX_PATH];
		text_format(path, sizeof(path), "%s/%s", folder, name);
		u64 write_time = 0;
		PlatformFileWriteTime(path, &write_time);

		// Into its place, the newest first. Full: the oldest goes.
		u32 place = telemetry->file_count;
		while((place > 0) && (telemetry->files[place - 1].write_time < write_time))
		{
			--place;
		}
		if(place >= TELEMETRY_MAX_FILES)
		{
			continue;
		}
		u32 last = (telemetry->file_count < TELEMETRY_MAX_FILES) ? telemetry->file_count++ : (TELEMETRY_MAX_FILES - 1);
		for(u32 move = last;
			move > place;
			--move)
		{
			telemetry->files[move] = telemetry->files[move - 1];
		}
		bytes_copy(telemetry->files[place].name, name, length + 1);
		telemetry->files[place].write_time = write_time;
	}
}

/** The frame with this number, 0 if there is none. They are in order. */
internal_f telemetry_frame_t*
TelemetryFindFrame(telemetry_t *telemetry, u32 number)
{
	u32 low = 0;
	u32 high = telemetry->frame_count;
	while(low < high)
	{
		u32 middle = (low + high) / 2;
		if(telemetry->frames[middle].number < number)
		{
			low = middle + 1;
		}
		else
		{
			high = middle;
		}
	}
	b32 b_found = (low < telemetry->frame_count) && (telemetry->frames[low].number == number);
	return b_found ? &telemetry->frames[low] : 0;
}

/** Cuts the events of a thread in frames. b_make: the frames are this thread's; if not, only the ones there already are. */
internal_f void
TelemetryCutFrames(telemetry_t *telemetry, u32 thread, b32 b_make)
{
	trace_event_t *events = telemetry->trace.events[thread];
	u32 count = telemetry->trace.threads[thread].event_count;
	u32 first = 0; // after the last Frame
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		trace_event_t *event = &events[idx];
		if(event->kind != TraceKind_Frame)
		{
			continue;
		}
		telemetry_frame_t *frame = 0;
		if(!b_make)
		{
			frame = TelemetryFindFrame(telemetry, event->value);
		}
		else if((telemetry->frame_count > 0) && (telemetry->frames[telemetry->frame_count - 1].number >= event->value))
		{
			frame = 0; // out of order: not something the engine writes
		}
		else if(telemetry->frame_count < TELEMETRY_MAX_FRAMES)
		{
			frame = &telemetry->frames[telemetry->frame_count++];
			*frame = {};
			frame->number = event->value;
		}
		else
		{
			telemetry->b_frames_cut = true;
			return;
		}

		if(frame)
		{
			// What ended after the last frame but began before this one is between the two, of nobody.
			while((first < idx) && (events[first].begin < event->begin))
			{
				++first;
			}
			telemetry_frame_thread_t *cut = &frame->threads[thread];
			cut->first_event = first;
			cut->end_event = idx;
			cut->begin = event->begin;
			cut->end = event->end;
			cut->wait = 0;
			// Backwards, the outer ones come first: a wait inside another one is already counted.
			u64 outer_begin = event->end + 1;
			for(u32 inner = idx;
				inner > first;
				--inner)
			{
				trace_event_t *wait = &events[inner - 1];
				if((wait->kind == TraceKind_Wait) && (wait->end <= outer_begin))
				{
					cut->wait += wait->end - wait->begin;
					outer_begin = wait->begin;
				}
			}
			u64 whole = cut->end - cut->begin;
			cut->wait = (cut->wait > whole) ? whole : cut->wait;
		}
		first = idx + 1;
	}
}

internal_f void
TelemetryMakeFrames(telemetry_t *telemetry)
{
	trace_file_t *trace = &telemetry->trace;
	telemetry->frame_count = 0;
	telemetry->b_frames_cut = false;

	// The frames are the engine thread's, which is there first; the other threads' go with theirs.
	u32 main_thread = 0;
	telemetry->gpu_thread = TRACE_MAX_THREADS;
	for(u32 idx = 0;
		idx < trace->header->thread_count;
		++idx)
	{
		if(cstr_compare(trace->threads[idx].name, (char*)TRACE_THREAD_ENGINE))
		{
			main_thread = idx;
		}
		if(cstr_compare(trace->threads[idx].name, (char*)TRACE_THREAD_GPU))
		{
			telemetry->gpu_thread = idx;
		}
	}
	telemetry->main_thread = main_thread;
	if(trace->header->thread_count > 0)
	{
		TelemetryCutFrames(telemetry, main_thread, true);
	}
	for(u32 thread = 0;
		thread < trace->header->thread_count;
		++thread)
	{
		if(thread != main_thread)
		{
			TelemetryCutFrames(telemetry, thread, false);
		}

		u32 deepest = 0;
		for(u32 idx = 0;
			idx < trace->threads[thread].event_count;
			++idx)
		{
			trace_event_t *event = &trace->events[thread][idx];
			if(event->kind != TraceKind_Counter) // not in the timeline
			{
				deepest = (event->depth > deepest) ? event->depth : deepest;
			}
		}
		telemetry->rows[thread] = (deepest + 1 > TELEMETRY_MAX_ROWS) ? TELEMETRY_MAX_ROWS : (deepest + 1);
	}

	for(u32 idx = 0;
		idx < telemetry->frame_count;
		++idx)
	{
		telemetry_frame_t *frame = &telemetry->frames[idx];
		for(u32 thread = 0;
			thread < TRACE_MAX_THREADS;
			++thread)
		{
			telemetry_frame_thread_t *cut = &frame->threads[thread];
			u64 time = cut->end - cut->begin;
			if(thread == telemetry->gpu_thread)
			{
				frame->gpu = time;
				continue;
			}
			u64 work = time - cut->wait;
			frame->whole = (time > frame->whole) ? time : frame->whole;
			frame->work = (work > frame->work) ? work : frame->work;
		}
		frame->load = (frame->gpu > frame->work) ? frame->gpu : frame->work;
	}
}

/** The smallest first (shell sort: there are at most TELEMETRY_MAX_FRAMES). */
internal_f void
TelemetrySortTimes(u64 *times, u32 count)
{
	for(u32 gap = count / 2;
		gap > 0;
		gap /= 2)
	{
		for(u32 idx = gap;
			idx < count;
			++idx)
		{
			u64 time = times[idx];
			u32 place = idx;
			while((place >= gap) && (times[place - gap] > time))
			{
				times[place] = times[place - gap];
				place -= gap;
			}
			times[place] = time;
		}
	}
}

/** The numbers of the whole recording. */
internal_f void
TelemetrySummary(telemetry_t *telemetry)
{
	telemetry->fps = 0.0;
	telemetry->work_average_ms = 0.0;
	telemetry->work_worst_ms = 0.0;
	telemetry->gpu_average_ms = 0.0;
	telemetry->load_median_ms = 0.0;
	telemetry->load_worst_share_ms = 0.0;
	telemetry->worst_frame = 0;
	telemetry->late_count = 0;
	telemetry->spike_load = 0;
	telemetry->spike_count = 0;
	u32 count = telemetry->frame_count;
	if(count == 0)
	{
		return;
	}

	SCRATCH_ARENA(telemetry->scratch);
	u64 *loads = push_array(temp_arena, count, u64);
	u64 work_sum = 0;
	u64 work_worst = 0;
	u64 gpu_sum = 0;
	u32 gpu_count = 0;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		telemetry_frame_t *frame = &telemetry->frames[idx];
		loads[idx] = frame->load;
		work_sum += frame->work;
		work_worst = (frame->work > work_worst) ? frame->work : work_worst;
		gpu_sum += frame->gpu;
		gpu_count += (frame->gpu > 0) ? 1 : 0;
		telemetry->late_count += (TelemetryMs(telemetry, frame->load) > TELEMETRY_BUDGET_MS) ? 1 : 0;
		if(frame->load > telemetry->frames[telemetry->worst_frame].load)
		{
			telemetry->worst_frame = idx;
		}
	}
	telemetry->work_average_ms = TelemetryMs(telemetry, work_sum) / count;
	telemetry->work_worst_ms = TelemetryMs(telemetry, work_worst);
	telemetry->gpu_average_ms = (gpu_count > 0) ? (TelemetryMs(telemetry, gpu_sum) / gpu_count) : 0.0;

	// From the start of the first one to the start of the last one: that is what all but the last one took.
	u64 first_begin = telemetry->frames[0].threads[telemetry->main_thread].begin;
	u64 last_begin = telemetry->frames[count - 1].threads[telemetry->main_thread].begin;
	if(last_begin > first_begin)
	{
		telemetry->fps = 1000.0 * (f64)(count - 1) / TelemetryMs(telemetry, last_begin - first_begin);
	}

	TelemetrySortTimes(loads, count);
	u64 median = loads[count / 2];
	telemetry->load_median_ms = TelemetryMs(telemetry, median);
	u32 worst_count = (count + 99) / 100;
	u64 worst_sum = 0;
	for(u32 idx = count - worst_count;
		idx < count;
		++idx)
	{
		worst_sum += loads[idx];
	}
	telemetry->load_worst_share_ms = TelemetryMs(telemetry, worst_sum) / worst_count;

	f64 ticks_per_ms = (f64)telemetry->trace.header->cpu_frequency / 1000.0;
	u64 least = (u64)(TELEMETRY_SPIKE_MIN_MS * ticks_per_ms);
	u64 budget = (u64)(TELEMETRY_BUDGET_MS * ticks_per_ms);
	telemetry->spike_load = median * TELEMETRY_SPIKE_TIMES;
	telemetry->spike_load = (telemetry->spike_load < least) ? least : telemetry->spike_load;
	telemetry->spike_load = (telemetry->spike_load > budget) ? budget : telemetry->spike_load;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		telemetry->spike_count += (telemetry->frames[idx].load > telemetry->spike_load) ? 1 : 0;
	}
}

global_f u32
TelemetryFindSpike(telemetry_t *telemetry, s32 direction)
{
	for(s64 idx = (s64)telemetry->frame + direction;
		(idx >= 0) && (idx < (s64)telemetry->frame_count);
		idx += direction)
	{
		if(telemetry->frames[idx].load > telemetry->spike_load)
		{
			return (u32)idx;
		}
	}
	return TELEMETRY_NO_FRAME;
}

global_f void
TelemetryMark(telemetry_t *telemetry, u32 name, b32 b_counter)
{
	telemetry->marked_name = name;
	telemetry->b_marked_counter = b_counter;
	telemetry->series_worst = 0;
	telemetry->series_average = 0.0;
	if(name == 0)
	{
		return;
	}
	f64 sum = 0.0;
	for(u32 idx = 0;
		idx < telemetry->frame_count;
		++idx)
	{
		u64 value = 0;
		for(u32 thread = 0;
			thread < telemetry->trace.header->thread_count;
			++thread)
		{
			telemetry_frame_thread_t *cut = &telemetry->frames[idx].threads[thread];
			trace_event_t *events = telemetry->trace.events[thread];
			if(cut->end_event == 0)
			{
				continue;
			}
			// Backwards, a call comes before the ones inside it: those of the same function (recursion) are counted already.
			u64 outer_begin = ~0ull;
			for(u32 event_idx = cut->end_event + 1;
				event_idx > cut->first_event;
				--event_idx)
			{
				trace_event_t *event = &events[event_idx - 1];
				if(event->name != name)
				{
					continue;
				}
				if(b_counter)
				{
					value = event->value; // the last one
					break;
				}
				if(event->end <= outer_begin)
				{
					value += event->end - event->begin;
					outer_begin = event->begin;
				}
			}
		}
		telemetry->series[idx] = value;
		telemetry->series_worst = (value > telemetry->series_worst) ? value : telemetry->series_worst;
		sum += (f64)value;
	}
	telemetry->series_average = telemetry->frame_count ? (sum / telemetry->frame_count) : 0.0;
}

/** Looked at backwards: the first one of each name is the last one of the frame, the one that counts. */
internal_f void
TelemetryAddCounter(telemetry_t *telemetry, trace_event_t *event)
{
	for(u32 idx = 0;
		idx < telemetry->counter_count;
		++idx)
	{
		if(telemetry->counters[idx].name == event->name)
		{
			return;
		}
	}
	if(telemetry->counter_count < TELEMETRY_MAX_COUNTERS)
	{
		telemetry_counter_t *counter = &telemetry->counters[telemetry->counter_count++];
		counter->name = event->name;
		counter->value = event->value;
	}
}

/** By name, so they do not change places from one frame to the next. */
internal_f void
TelemetrySortCounters(telemetry_t *telemetry)
{
	for(u32 idx = 1;
		idx < telemetry->counter_count;
		++idx)
	{
		telemetry_counter_t counter = telemetry->counters[idx];
		u32 place = idx;
		while((place > 0) && (telemetry->counters[place - 1].name > counter.name))
		{
			telemetry->counters[place] = telemetry->counters[place - 1];
			--place;
		}
		telemetry->counters[place] = counter;
	}
}

/** The frame picked, added up by function and thread. */
internal_f void
TelemetryAddUp(telemetry_t *telemetry)
{
	telemetry->stat_count = 0;
	telemetry->counter_count = 0;
	if(telemetry->frame >= telemetry->frame_count)
	{
		return;
	}
	telemetry_frame_t *frame = &telemetry->frames[telemetry->frame];
	for(u32 thread = 0;
		thread < telemetry->trace.header->thread_count;
		++thread)
	{
		telemetry_frame_thread_t *cut = &frame->threads[thread];
		trace_event_t *events = telemetry->trace.events[thread];
		if(cut->end_event == 0)
		{
			continue;
		}

		// Backwards: each call comes before the ones it makes. `open` is the way down to the one being looked at.
		trace_event_t *open[256] = {};
		telemetry_stat_t *open_stats[256] = {};
		for(u32 idx = cut->end_event + 1;
			idx > cut->first_event;
			--idx)
		{
			trace_event_t *event = &events[idx - 1];
			u64 time = event->end - event->begin;
			if(event->kind == TraceKind_Counter)
			{
				TelemetryAddCounter(telemetry, event);
				continue;
			}

			telemetry_stat_t *stat = 0;
			for(u32 search = 0;
				!stat && (search < telemetry->stat_count);
				++search)
			{
				telemetry_stat_t *candidate = &telemetry->stats[search];
				if((candidate->name == event->name) && (candidate->thread == thread))
				{
					stat = candidate;
				}
			}
			if(!stat && (telemetry->stat_count < TELEMETRY_MAX_STATS))
			{
				stat = &telemetry->stats[telemetry->stat_count++];
				*stat = {};
				stat->name = event->name;
				stat->thread = thread;
				stat->kind = event->kind;
			}

			b32 b_inside_itself = false;
			for(u32 depth = 0;
				depth < event->depth;
				++depth)
			{
				b_inside_itself |= open[depth] && (open[depth]->name == event->name) && (open[depth]->begin <= event->begin) &&
					(open[depth]->end >= event->end);
			}
			if(stat)
			{
				++stat->calls;
				stat->own += time;
				stat->total += b_inside_itself ? 0 : time;
				stat->max = (time > stat->max) ? time : stat->max;
				stat->bytes += (event->kind == TraceKind_Frame) ? 0 : event->value;
			}
			if(event->depth > 0)
			{
				trace_event_t *parent = open[event->depth - 1];
				telemetry_stat_t *parent_stat = open_stats[event->depth - 1];
				if(parent && parent_stat && (parent->begin <= event->begin) && (parent->end >= event->end))
				{
					parent_stat->own -= time;
				}
			}
			open[event->depth] = event;
			open_stats[event->depth] = stat;
		}
	}
}

internal_f u64
TelemetryStatValue(telemetry_stat_t *stat, u32 sort)
{
	u64 values[TelemetrySort_Num];
	values[TelemetrySort_Own] = stat->own;
	values[TelemetrySort_Total] = stat->total;
	values[TelemetrySort_Max] = stat->max;
	values[TelemetrySort_Calls] = stat->calls;
	return values[sort];
}

/** The biggest first; the waits after all that works. */
internal_f void
TelemetrySortStats(telemetry_t *telemetry)
{
	for(u32 idx = 1;
		idx < telemetry->stat_count;
		++idx)
	{
		telemetry_stat_t stat = telemetry->stats[idx];
		b32 b_wait = (stat.kind == TraceKind_Wait);
		u64 value = TelemetryStatValue(&stat, telemetry->sort);
		u32 place = idx;
		while(place > 0)
		{
			telemetry_stat_t *before = &telemetry->stats[place - 1];
			b32 b_before_wait = (before->kind == TraceKind_Wait);
			b32 b_goes_first = (b_wait != b_before_wait) ? !b_wait : (value > TelemetryStatValue(before, telemetry->sort));
			if(!b_goes_first)
			{
				break;
			}
			telemetry->stats[place] = *before;
			--place;
		}
		telemetry->stats[place] = stat;
	}
}

/** The timeline on the whole frame picked: from the first thread that starts it to the last one that ends it. */
internal_f void
TelemetryViewFrame(telemetry_t *telemetry)
{
	if(!telemetry->b_loaded)
	{
		return;
	}
	u64 start = telemetry->trace.header->begin;
	u64 begin = start;
	u64 end = telemetry->trace.header->end;
	if(telemetry->frame < telemetry->frame_count)
	{
		begin = ~0ull;
		end = 0;
		for(u32 idx = 0;
			idx < TRACE_MAX_THREADS;
			++idx)
		{
			telemetry_frame_thread_t *thread = &telemetry->frames[telemetry->frame].threads[idx];
			if(thread->end_event > 0)
			{
				begin = (thread->begin < begin) ? thread->begin : begin;
				end = (thread->end > end) ? thread->end : end;
			}
		}
		if(end <= begin)
		{
			begin = start;
			end = telemetry->trace.header->end;
		}
	}
	telemetry->view_begin = (f64)(begin - start);
	telemetry->view_end = (f64)(end - start);
	if(telemetry->view_end <= telemetry->view_begin)
	{
		telemetry->view_end = telemetry->view_begin + 1.0;
	}
}

global_f void
TelemetryPickFrame(telemetry_t *telemetry, u32 frame)
{
	telemetry->frame = frame;
	TelemetryAddUp(telemetry);
	TelemetrySortStats(telemetry);
	TelemetrySortCounters(telemetry);
	TelemetryViewFrame(telemetry);
}

global_f b32
TelemetryOpen(telemetry_t *telemetry, char *folder, char *name)
{
	telemetry->b_loaded = false;
	telemetry->error[0] = 0;
	telemetry->name[0] = 0;
	telemetry->frame_count = 0;
	telemetry->stat_count = 0;
	telemetry->frame = 0;
	telemetry->counter_count = 0;
	telemetry->marked_name = 0;
	telemetry->hover = 0;
	telemetry->hover_frame = TELEMETRY_NO_FRAME;
	telemetry->b_measured = false;
	telemetry->b_measuring = false;
	reset_arena(telemetry->file_memory);

	char path[PLATFORM_MAX_PATH];
	text_format(path, sizeof(path), "%s/%s", folder, name);
	char *reason = 0;
	if(!TraceFileRead(telemetry->file_memory, path, &telemetry->trace, &reason))
	{
		text_format(telemetry->error, sizeof(telemetry->error), "%s: %s", name, reason);
		LOG(LogTrace, Error, "Could not open %s: %s", path, reason);
		return false;
	}
	text_format(telemetry->name, sizeof(telemetry->name), "%s", name);
	telemetry->b_loaded = true;
	TelemetryMakeFrames(telemetry);

	TelemetrySummary(telemetry);
	TelemetryPickFrame(telemetry, telemetry->worst_frame);
	LOG(LogTrace, Log, "%s: %u frames", path, telemetry->frame_count);
	return true;
}

/////////////////////
//// Drawing

/** As much of the text as fits in width. Returns how many letters. */
internal_f u32
TelemetryDrawText(ui_draw_list_t *draw, font_t *font, f32 x, f32 y, f32 width, char *text, ui_color_t color)
{
	u32 length = cstr_size(text);
	while((length > 0) && (FontTextWidth(font, text, length) > width))
	{
		--length;
	}
	if(length > 0)
	{
		FontEmit(draw, font, x, y, text, length, color);
	}
	return length;
}

/** How many frames each bar of the graph is, and how wide. */
internal_f void
TelemetryGraphBars(telemetry_t *telemetry, f32 width, u32 *out_frames_per_bar, f32 *out_bar_width)
{
	u32 room = (u32)(width / TELEMETRY_BAR_MIN_WIDTH);
	room = (room > 0) ? room : 1;
	u32 per_bar = (telemetry->frame_count + room - 1) / room;
	per_bar = (per_bar > 0) ? per_bar : 1;
	u32 bars = (telemetry->frame_count + per_bar - 1) / per_bar;
	f32 bar_width = (bars > 0) ? (f32)(u32)(width / (f32)bars) : width;
	*out_frames_per_bar = per_bar;
	*out_bar_width = (bar_width > 16.0f) ? 16.0f : bar_width;
}

/** What the graph shows of a frame: what is marked, or how long it worked. */
internal_f u64
TelemetryGraphValue(telemetry_t *telemetry, u32 frame)
{
	return (telemetry->marked_name > 0) ? telemetry->series[frame] : telemetry->frames[frame].load;
}

/** What is marked, as it is said: a counter is a number, a function a time. */
internal_f void
TelemetryValueText(telemetry_t *telemetry, char *text, u32 capacity, f64 value)
{
	if(telemetry->b_marked_counter)
	{
		f64 whole = (f64)(s64)value;
		text_format(text, capacity, (whole == value) ? (char*)"%.0f" : (char*)"%.1f", value);
	}
	else
	{
		text_format(text, capacity, "%.3f ms", 1000.0 * value / (f64)telemetry->trace.header->cpu_frequency);
	}
}

/** The frame of these with the most to show: what a bar of several shows, and what a click on it picks. */
internal_f u32
TelemetryWorstOf(telemetry_t *telemetry, u32 first, u32 count)
{
	u32 result = first;
	u64 worst = 0;
	for(u32 idx = first;
		(idx < first + count) && (idx < telemetry->frame_count);
		++idx)
	{
		u64 value = TelemetryGraphValue(telemetry, idx);
		if(value > worst)
		{
			worst = value;
			result = idx;
		}
	}
	return result;
}

/** The graph while something is marked: how much of it there was in each frame. */
internal_f void
TelemetryDrawSeries(telemetry_t *telemetry, ui_draw_list_t *draw, ui_rect_t rect, u32 per_bar, f32 bar_width)
{
	f32 height = rect.y1 - rect.y0;
	f64 top = (f64)telemetry->series_worst * 1.25;
	top = (top < 1.0) ? 1.0 : top;
	f32 x = rect.x0;
	for(u32 first = 0;
		first < telemetry->frame_count;
		first += per_bar)
	{
		u64 value = telemetry->series[TelemetryWorstOf(telemetry, first, per_bar)];
		f32 x1 = x + ((bar_width > 2.0f) ? (bar_width - 1.0f) : bar_width);
		if((telemetry->frame >= first) && (telemetry->frame < first + per_bar))
		{
			UIDrawRect(draw, ui_rect_t{ x, rect.y0, x1, rect.y1 }, UI_COLOR(255, 255, 255, 60));
		}
		UIDrawRect(draw, ui_rect_t{ x, rect.y1 - (f32)((f64)value / top) * height, x1, rect.y1 }, TELEMETRY_COLOR_MARKED);
		x += bar_width;
	}

	char average[32];
	char worst[32];
	char text[TRACE_NAME_MAX + 96];
	TelemetryValueText(telemetry, average, sizeof(average), telemetry->series_average);
	TelemetryValueText(telemetry, worst, sizeof(worst), (f64)telemetry->series_worst);
	char *name = telemetry->trace.names[telemetry->marked_name];
	text_format(text, sizeof(text), "%s in each frame:  %s average,  %s at most", name, average, worst);
	f32 width = FontTextWidth(telemetry->font, text, cstr_size(text));
	f32 text_height = FontLineHeight(telemetry->font);
	UIDrawRect(draw, ui_rect_t{ rect.x0, rect.y0, rect.x0 + width + 12.0f, rect.y0 + text_height + 4.0f }, UI_COLOR(22, 22, 28, 220));
	TelemetryDrawText(draw, telemetry->font, rect.x0 + 6.0f, rect.y0 + 2.0f, rect.x1 - rect.x0 - 12.0f, text,
	                  UI_COLOR(225, 225, 230, 255));
}

internal_f void
TelemetryDrawGraph(ui_draw_list_t *draw, ui_box_t *box)
{
	telemetry_t *telemetry = g_telemetry_drawn;
	ui_rect_t rect = box->rect;
	UIDrawSetClip(draw, box->visible_rect);
	f32 height = rect.y1 - rect.y0;
	u32 per_bar = 1;
	f32 bar_width = 1.0f;
	TelemetryGraphBars(telemetry, rect.x1 - rect.x0, &per_bar, &bar_width);
	if(telemetry->frame_count == 0)
	{
		return;
	}
	if(telemetry->marked_name > 0)
	{
		TelemetryDrawSeries(telemetry, draw, rect, per_bar, bar_width);
		return;
	}

	// As high as the most worked frame, so the work is seen also when it is 0.2 ms; never less than 1 ms, nor more than a
	// bit over a 60 FPS frame: a longer one is cut, or it would flatten the others. The same for what they waited.
	f64 top_ms = TelemetryMs(telemetry, telemetry->frames[telemetry->worst_frame].load) * 1.25;
	top_ms = (top_ms < 1.0) ? 1.0 : top_ms;
	top_ms = (top_ms > TELEMETRY_BUDGET_MS * 1.25) ? (TELEMETRY_BUDGET_MS * 1.25) : top_ms;

	f32 x = rect.x0;
	for(u32 first = 0;
		first < telemetry->frame_count;
		first += per_bar)
	{
		telemetry_frame_t *frame = &telemetry->frames[TelemetryWorstOf(telemetry, first, per_bar)];
		f64 shares[3] = { TelemetryMs(telemetry, frame->whole), TelemetryMs(telemetry, frame->work), TelemetryMs(telemetry, frame->gpu) };
		for(u32 idx = 0;
			idx < (ArrayCount(shares));
			++idx)
		{
			shares[idx] = ((shares[idx] > top_ms) ? top_ms : shares[idx]) / top_ms;
		}
		f32 x1 = x + ((bar_width > 2.0f) ? (bar_width - 1.0f) : bar_width);
		b32 b_picked = (telemetry->frame >= first) && (telemetry->frame < first + per_bar);

		if(b_picked)
		{
			UIDrawRect(draw, ui_rect_t{ x, rect.y0, x1, rect.y1 }, UI_COLOR(255, 140, 0, 70));
		}
		UIDrawRect(draw, ui_rect_t{ x, rect.y1 - (f32)shares[0] * height, x1, rect.y1 }, TELEMETRY_COLOR_WAIT);
		ui_color_t color = (TelemetryMs(telemetry, frame->load) > TELEMETRY_BUDGET_MS) ? TELEMETRY_COLOR_LATE : TELEMETRY_COLOR_WORK;
		UIDrawRect(draw, ui_rect_t{ x, rect.y1 - (f32)shares[1] * height, x1, rect.y1 }, b_picked ? TELEMETRY_COLOR_MARKED : color);
		if(frame->gpu > 0)
		{
			f32 y = rect.y1 - (f32)shares[2] * height;
			UIDrawRect(draw, ui_rect_t{ x, y - 1.0f, x1, y + 1.0f }, TELEMETRY_COLOR_GPU);
		}
		x += bar_width;
	}

	// 60 and 120 FPS if they are in the scale, and half of it if none is.
	f64 lines_ms[3] = { TELEMETRY_BUDGET_MS, TELEMETRY_BUDGET_MS * 0.5, top_ms * 0.5 };
	u32 line_count = (top_ms > lines_ms[1]) ? 2 : 3;
	for(u32 idx = 0;
		idx < line_count;
		++idx)
	{
		if(lines_ms[idx] > top_ms)
		{
			continue;
		}
		f32 y = rect.y1 - (f32)(lines_ms[idx] / top_ms) * height;
		UIDrawRect(draw, ui_rect_t{ rect.x0, y, rect.x1, y + 1.0f }, TELEMETRY_COLOR_LINE);
		char text[32];
		text_format(text, sizeof(text), "%.1f ms", lines_ms[idx]);
		TelemetryDrawText(draw, telemetry->font, rect.x1 - 56.0f, y + 1.0f, 56.0f, text, UI_COLOR(170, 170, 180, 255));
	}
}

/** The first event that ends at this time or later (they are in the order they ended). */
internal_f u32
TelemetryFirstEndingAt(trace_event_t *events, u32 count, u64 time)
{
	u32 low = 0;
	u32 high = count;
	while(low < high)
	{
		u32 middle = (low + high) / 2;
		if(events[middle].end < time)
		{
			low = middle + 1;
		}
		else
		{
			high = middle;
		}
	}
	return low;
}

/** Calls too short to be seen one by one, next to each other in a row: one bar. */
struct telemetry_crumbs_t
{
	f32 x0;
	f32 x1;
	ui_color_t color;
	b32 b_any;
};

internal_f void
TelemetryDrawCrumbs(ui_draw_list_t *draw, telemetry_crumbs_t *crumbs, f32 y, u32 *bars)
{
	if(crumbs->b_any && (*bars < TELEMETRY_MAX_BARS))
	{
		f32 x1 = (crumbs->x1 < crumbs->x0 + 1.0f) ? (crumbs->x0 + 1.0f) : crumbs->x1;
		UIDrawRect(draw, ui_rect_t{ crumbs->x0, y, x1, y + TELEMETRY_ROW_HEIGHT - 1.0f }, crumbs->color);
		++*bars;
	}
	crumbs->b_any = false;
}

internal_f void
TelemetryDrawRuler(telemetry_t *telemetry, ui_draw_list_t *draw, ui_rect_t bars, f32 bottom)
{
	f64 ticks_per_ms = (f64)telemetry->trace.header->cpu_frequency / 1000.0;
	f64 view_ms = (telemetry->view_end - telemetry->view_begin) / ticks_per_ms;
	f64 pixels_per_ms = (f64)(bars.x1 - bars.x0) / view_ms;

	// 1, 2, 5, 10, 20... : the first step that leaves room for its text.
	f64 step = 0.0001;
	f64 factors[3] = { 2.0, 2.5, 2.0 };
	for(u32 idx = 0;
		(idx < 40) && (step * pixels_per_ms < 90.0);
		++idx)
	{
		step *= factors[idx % 3];
	}

	// From the start of the frame picked.
	f64 zero = 0.0;
	if(telemetry->frame < telemetry->frame_count)
	{
		u64 begin = ~0ull;
		for(u32 idx = 0;
			idx < TRACE_MAX_THREADS;
			++idx)
		{
			telemetry_frame_thread_t *thread = &telemetry->frames[telemetry->frame].threads[idx];
			if((thread->end_event > 0) && (thread->begin < begin))
			{
				begin = thread->begin;
			}
		}
		zero = (f64)(begin - telemetry->trace.header->begin);
	}
	f64 first_ms = (telemetry->view_begin - zero) / ticks_per_ms;
	s64 number = (s64)(first_ms / step) - 1;
	for(u32 idx = 0;
		idx < 64;
		++idx)
	{
		f64 ms = (f64)(number + (s64)idx) * step;
		f32 x = bars.x0 + (f32)((ms - first_ms) * pixels_per_ms);
		if(x < bars.x0)
		{
			continue;
		}
		if(x > bars.x1)
		{
			break;
		}
		UIDrawRect(draw, ui_rect_t{ x, bars.y0, x + 1.0f, bottom }, TELEMETRY_COLOR_LINE);
		char text[32];
		text_format(text, sizeof(text), (step < 0.001) ? (char*)"%.4f ms" : ((step < 0.1) ? (char*)"%.3f ms" : (char*)"%.1f ms"), ms);
		TelemetryDrawText(draw, telemetry->font, x + 3.0f, bars.y0 + 1.0f, 86.0f, text, UI_COLOR(170, 170, 180, 255));
	}
}

/** The piece of the timeline measured with Shift + drag, and how long it is. */
internal_f void
TelemetryDrawMeasure(telemetry_t *telemetry, ui_draw_list_t *draw, ui_rect_t visible, ui_rect_t bars, f64 pixels_per_tick)
{
	b32 b_backwards = (telemetry->measure_end < telemetry->measure_begin);
	f64 begin = b_backwards ? telemetry->measure_end : telemetry->measure_begin;
	f64 end = b_backwards ? telemetry->measure_begin : telemetry->measure_end;
	f64 room = (f64)(bars.x1 - bars.x0);
	f64 left = (begin - telemetry->view_begin) * pixels_per_tick;
	f64 right = (end - telemetry->view_begin) * pixels_per_tick;
	if((right < 0.0) || (left > room))
	{
		return;
	}
	f32 x0 = bars.x0 + (f32)((left < 0.0) ? 0.0 : left);
	f32 x1 = bars.x0 + (f32)((right > room) ? room : right);
	visible.x0 = (visible.x0 < bars.x0) ? bars.x0 : visible.x0;
	UIDrawSetClip(draw, visible);
	UIDrawRect(draw, ui_rect_t{ x0, bars.y0, x1, bars.y1 }, UI_COLOR(255, 255, 255, 36));
	UIDrawRect(draw, ui_rect_t{ x0, bars.y0, x0 + 1.0f, bars.y1 }, UI_COLOR(255, 255, 255, 200));
	UIDrawRect(draw, ui_rect_t{ x1 - 1.0f, bars.y0, x1, bars.y1 }, UI_COLOR(255, 255, 255, 200));

	char text[32];
	text_format(text, sizeof(text), "%.4f ms", 1000.0 * (end - begin) / (f64)telemetry->trace.header->cpu_frequency);
	font_t *font = telemetry->font;
	f32 width = FontTextWidth(font, text, cstr_size(text)) + 12.0f;
	f32 height = FontLineHeight(font) + 4.0f;
	f32 x = (x0 + x1 - width) * 0.5f;
	x = (x + width > bars.x1) ? (bars.x1 - width) : x;
	x = (x < bars.x0) ? bars.x0 : x;
	f32 y = bars.y1 - height - 4.0f;
	UIDrawRect(draw, ui_rect_t{ x, y, x + width, y + height }, UI_COLOR(22, 22, 28, 255));
	FontEmit(draw, font, x + 6.0f, y + 2.0f, text, cstr_size(text), UI_COLOR(255, 255, 255, 255));
}

internal_f void
TelemetryDrawTimeline(ui_draw_list_t *draw, ui_box_t *box)
{
	telemetry_t *telemetry = g_telemetry_drawn;
	telemetry->hover = 0;
	if(!telemetry->b_loaded)
	{
		return;
	}
	ui_rect_t rect = box->rect;
	ui_rect_t bars_rect = rect;
	bars_rect.x0 += TELEMETRY_LABEL_WIDTH;
	if(bars_rect.x1 <= bars_rect.x0)
	{
		return;
	}
	UIDrawSetClip(draw, box->visible_rect);
	TelemetryDrawRuler(telemetry, draw, bars_rect, rect.y1);

	u64 start = telemetry->trace.header->begin;
	f64 pixels_per_tick = (f64)(bars_rect.x1 - bars_rect.x0) / (telemetry->view_end - telemetry->view_begin);
	u64 view_begin = start + (u64)telemetry->view_begin;
	u64 view_end = start + (u64)telemetry->view_end + 1;
	u32 bars = 0;
	u32 letters = 0;
	f32 y = rect.y0 + TELEMETRY_RULER_HEIGHT;
	font_t *font = telemetry->font;
	f32 text_y = (TELEMETRY_ROW_HEIGHT - FontLineHeight(font)) * 0.5f;

	for(u32 thread = 0;
		thread < telemetry->trace.header->thread_count;
		++thread)
	{
		UIDrawSetClip(draw, box->visible_rect);
		TelemetryDrawText(draw, font, rect.x0 + 6.0f, y + text_y, TELEMETRY_LABEL_WIDTH - 8.0f,
		                  telemetry->trace.threads[thread].name, UI_COLOR(225, 225, 230, 255));
		ui_rect_t clip = box->visible_rect;
		clip.x0 = (clip.x0 < bars_rect.x0) ? bars_rect.x0 : clip.x0;
		UIDrawSetClip(draw, clip);

		trace_event_t *events = telemetry->trace.events[thread];
		u32 count = telemetry->trace.threads[thread].event_count;
		telemetry_crumbs_t crumbs[TELEMETRY_MAX_ROWS] = {};
		for(u32 idx = TelemetryFirstEndingAt(events, count, view_begin);
			idx < count;
			++idx)
		{
			trace_event_t *event = &events[idx];
			if((event->begin < view_end) && (event->depth < TELEMETRY_MAX_ROWS) && (event->kind != TraceKind_Counter))
			{
				f32 row_y = y + (f32)event->depth * TELEMETRY_ROW_HEIGHT;
				// Cut to what is seen before f32: a long one zoomed in would be millions of pixels.
				f64 left = ((f64)(event->begin - start) - telemetry->view_begin) * pixels_per_tick;
				f64 right = ((f64)(event->end - start) - telemetry->view_begin) * pixels_per_tick;
				f64 room = (f64)(bars_rect.x1 - bars_rect.x0);
				f32 x0 = bars_rect.x0 + (f32)((left < 0.0) ? 0.0 : left);
				f32 x1 = bars_rect.x0 + (f32)((right > room) ? room : right);

				b32 b_hover = telemetry->b_mouse_in_timeline && (telemetry->mouse_y >= row_y) &&
					(telemetry->mouse_y < row_y + TELEMETRY_ROW_HEIGHT) && (telemetry->mouse_x >= x0 - 0.5f) &&
					(telemetry->mouse_x <= x1 + 0.5f);
				if(b_hover)
				{
					telemetry->hover = event;
					telemetry->hover_thread = thread;
				}

				ui_color_t color = k_telemetry_colors[event->name % (ArrayCount(k_telemetry_colors))];
				ui_color_t text_color = UI_COLOR(240, 240, 245, 255);
				if(event->kind != TraceKind_Work)
				{
					color = (event->kind == TraceKind_Wait) ? TELEMETRY_COLOR_WAIT : TELEMETRY_COLOR_FRAME;
					text_color = UI_COLOR(165, 165, 175, 255);
				}
				if(event->name == telemetry->marked_name)
				{
					color = UI_COLOR(255, 140, 0, 255);
					text_color = UI_COLOR(20, 20, 24, 255);
				}

				telemetry_crumbs_t *row = &crumbs[event->depth];
				if(x1 - x0 < 3.0f)
				{
					if(!row->b_any || (x0 - row->x1 > 2.0f))
					{
						TelemetryDrawCrumbs(draw, row, row_y, &bars);
						row->x0 = x0;
						row->color = color;
						row->b_any = true;
					}
					row->x1 = x1;
					row->color = (event->name == telemetry->marked_name) ? color : row->color;
				}
				else if(bars < TELEMETRY_MAX_BARS)
				{
					TelemetryDrawCrumbs(draw, row, row_y, &bars);
					ui_rect_t bar = { x0, row_y, x1 - 1.0f, row_y + TELEMETRY_ROW_HEIGHT - 1.0f };
					UIDrawRect(draw, bar, color);
					++bars;
					if((x1 - x0 > 30.0f) && (letters < TELEMETRY_MAX_LETTERS))
					{
						char text[TRACE_NAME_MAX + 32];
						if(event->kind == TraceKind_Frame)
						{
							text_format(text, sizeof(text), "Frame %u  %.2f ms", event->value,
							            TelemetryMs(telemetry, event->end - event->begin));
						}
						else
						{
							text_format(text, sizeof(text), "%s  %.3f ms", telemetry->trace.names[event->name],
							            TelemetryMs(telemetry, event->end - event->begin));
						}
						letters += TelemetryDrawText(draw, font, x0 + 4.0f, row_y + text_y, x1 - x0 - 8.0f, text, text_color);
					}
				}
			}
			// After an outermost one that goes past the view there is nothing that begins in it.
			if((event->depth == 0) && (event->end >= view_end))
			{
				break;
			}
		}
		for(u32 row = 0;
			row < TELEMETRY_MAX_ROWS;
			++row)
		{
			TelemetryDrawCrumbs(draw, &crumbs[row], y + (f32)row * TELEMETRY_ROW_HEIGHT, &bars);
		}
		y += (f32)telemetry->rows[thread] * TELEMETRY_ROW_HEIGHT + TELEMETRY_THREAD_GAP;
	}
	if(telemetry->b_measured)
	{
		TelemetryDrawMeasure(telemetry, draw, box->visible_rect, bars_rect, pixels_per_tick);
	}
	UIDrawSetClip(draw, box->visible_rect);
}

#define TELEMETRY_TOOLTIP_LINES 8

struct telemetry_tooltip_t
{
	char lines[TELEMETRY_TOOLTIP_LINES][96];
	u32 count;
};
static_assert(TRACE_MAX_THREADS + 2 <= TELEMETRY_TOOLTIP_LINES, "The one of a frame has a line for each thread");

internal_f void
TelemetryCallTooltip(telemetry_t *telemetry, telemetry_tooltip_t *tooltip)
{
	trace_event_t *event = telemetry->hover;
	f64 ms = TelemetryMs(telemetry, event->end - event->begin);
	text_format(tooltip->lines[0], sizeof(tooltip->lines[0]), "%s", telemetry->trace.names[event->name]);
	text_format(tooltip->lines[1], sizeof(tooltip->lines[1]), "%.4f ms  (%s)", ms,
	            telemetry->trace.threads[telemetry->hover_thread].name);
	tooltip->count = 2;
	if((event->kind == TraceKind_Work) && (event->value > 0) && (ms > 0.0))
	{
		f64 gigabytes = (f64)event->value / (1024.0 * 1024.0 * 1024.0);
		text_format(tooltip->lines[2], sizeof(tooltip->lines[2]), "%u bytes, %.3f GB/s", event->value, gigabytes / (ms / 1000.0));
		tooltip->count = 3;
	}
}

internal_f void
TelemetryFrameTooltip(telemetry_t *telemetry, telemetry_tooltip_t *tooltip)
{
	telemetry_frame_t *frame = &telemetry->frames[telemetry->hover_frame];
	text_format(tooltip->lines[0], sizeof(tooltip->lines[0]), "Frame %u: %.2f ms", frame->number, TelemetryMs(telemetry, frame->whole));
	tooltip->count = 1;
	if(telemetry->marked_name > 0)
	{
		char value[32];
		TelemetryValueText(telemetry, value, sizeof(value), (f64)telemetry->series[telemetry->hover_frame]);
		text_format(tooltip->lines[1], sizeof(tooltip->lines[1]), "%s: %s", telemetry->trace.names[telemetry->marked_name], value);
		tooltip->count = 2;
	}
	for(u32 thread = 0;
		thread < telemetry->trace.header->thread_count;
		++thread)
	{
		telemetry_frame_thread_t *cut = &frame->threads[thread];
		if(cut->end_event > 0)
		{
			text_format(tooltip->lines[tooltip->count], sizeof(tooltip->lines[0]), "%s worked %.3f ms",
			            telemetry->trace.threads[thread].name, TelemetryMs(telemetry, cut->end - cut->begin - cut->wait));
			++tooltip->count;
		}
	}
}

/** What is under the mouse, next to it. Over everything: after UIEndFrame. */
internal_f void
TelemetryDrawTooltip(telemetry_tooltip_t *tooltip, ui_draw_list_t *draw, ui_input_t *input, font_t *font)
{
	u32 count = tooltip->count;
	f32 line_height = FontLineHeight(font);
	f32 width = 0.0f;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		f32 line_width = FontTextWidth(font, tooltip->lines[idx], cstr_size(tooltip->lines[idx]));
		width = (line_width > width) ? line_width : width;
	}
	width += 12.0f;
	f32 height = line_height * (f32)count + 8.0f;
	f32 x = input->mouse_x + 14.0f;
	f32 y = input->mouse_y + 18.0f;
	x = (x + width > input->window_width) ? (input->window_width - width) : x;
	y = (y + height > input->window_height) ? (input->mouse_y - height - 4.0f) : y;

	UIDrawSetClip(draw, UI_RECT_NO_CLIP);
	UIDrawRect(draw, ui_rect_t{ x - 1.0f, y - 1.0f, x + width + 1.0f, y + height + 1.0f }, UI_COLOR(255, 140, 0, 255));
	UIDrawRect(draw, ui_rect_t{ x, y, x + width, y + height }, UI_COLOR(22, 22, 28, 255));
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		FontEmit(draw, font, x + 6.0f, y + 4.0f + line_height * (f32)idx, tooltip->lines[idx], cstr_size(tooltip->lines[idx]),
		         UI_COLOR(225, 225, 230, 255));
	}
}

/////////////////////
//// The UI

/** To jump to the frames worth looking at, and how bad they are. */
internal_f void
TelemetryBuildFrameRow(telemetry_t *telemetry, ui_state_t *ui)
{
	UIRowBegin(ui, "");
	u32 frame = TELEMETRY_NO_FRAME;
	if(UIButton(ui, "Worst frame").b_clicked)
	{
		frame = telemetry->worst_frame;
	}
	UISpacer(ui, 4.0f);
	if(UIButton(ui, "< Spike").b_clicked)
	{
		frame = TelemetryFindSpike(telemetry, -1);
	}
	UISpacer(ui, 4.0f);
	if(UIButton(ui, "Spike >").b_clicked)
	{
		frame = TelemetryFindSpike(telemetry, 1);
	}
	UISpacer(ui, 12.0f);
	if(telemetry->frame_count > 0)
	{
		if(frame != TELEMETRY_NO_FRAME)
		{
			TelemetryPickFrame(telemetry, frame);
		}
		char text[256];
		text_format(text, sizeof(text), "%u spikes (over %.2f ms)   work per frame: %.2f ms median, %.2f ms the worst 1%%, %.2f ms the worst   "
		            "%u over %.1f ms###numbers", telemetry->spike_count, TelemetryMs(telemetry, telemetry->spike_load),
		            telemetry->load_median_ms, telemetry->load_worst_share_ms,
		            TelemetryMs(telemetry, telemetry->frames[telemetry->worst_frame].load), telemetry->late_count, TELEMETRY_BUDGET_MS);
		UILabel(ui, text);
	}
	UIRowEnd(ui);
}

internal_f void
TelemetryBuildFilePanel(telemetry_t *telemetry, ui_state_t *ui, f32 width)
{
	UIPanelBegin(ui, "Telemetry", ui_rect_t{ TELEMETRY_MARGIN, TELEMETRY_MARGIN, width - TELEMETRY_MARGIN, TELEMETRY_MARGIN });
	UIRowBegin(ui, "");
	char *current = telemetry->name[0] ? telemetry->name : (char*)"(none)";
	char open_name[TELEMETRY_FILE_NAME_MAX] = {};
	if(UIDropdownBegin(ui, "Trace###trace_file", current, cstr_size(current)))
	{
		for(u32 idx = 0;
			idx < telemetry->file_count;
			++idx)
		{
			char *name = telemetry->files[idx].name;
			if(UIDropdownItem(ui, name, cstr_compare(name, telemetry->name)))
			{
				text_format(open_name, sizeof(open_name), "%s", name);
			}
		}
		UIDropdownEnd(ui);
	}
	UISpacer(ui, 6.0f);
	b32 b_refresh = UIButton(ui, "Refresh").b_clicked;
	UISpacer(ui, 12.0f);

	char text[256];
	if(telemetry->b_loaded)
	{
		trace_file_header_t *header = telemetry->trace.header;
		u32 platform = (header->platform < (ArrayCount(k_telemetry_platforms))) ? header->platform : 0;
		char gpu[64] = "GPU not measured";
		if(telemetry->gpu_average_ms > 0.0)
		{
			text_format(gpu, sizeof(gpu), "GPU %.2f ms (%s works more)", telemetry->gpu_average_ms,
			            (telemetry->gpu_average_ms > telemetry->work_average_ms) ? "it" : "the CPU");
		}
		text_format(text, sizeof(text), "%u frames%s in %.1f s, %.1f FPS   average work: CPU %.2f ms, %s   %s, %s build###info",
		            telemetry->frame_count, telemetry->b_frames_cut ? " (there are more)" : "",
		            TelemetryMs(telemetry, header->end - header->begin) / 1000.0, telemetry->fps, telemetry->work_average_ms, gpu,
		            k_telemetry_platforms[platform], header->b_release ? "release" : "debug");
	}
	else if(telemetry->error[0])
	{
		text_format(text, sizeof(text), "%s###info", telemetry->error);
	}
	else
	{
		text_format(text, sizeof(text), "No traces yet: F9 in the editor or the game records, F9 again stops###info");
	}
	UILabel(ui, text);
	UIRowEnd(ui);
	UISpacer(ui, 4.0f);
	TelemetryBuildFrameRow(telemetry, ui);
	UIPanelEnd(ui);

	if(b_refresh)
	{
		TelemetryFindFiles(telemetry, (char*)TRACE_FOLDER);
		if(!telemetry->b_loaded && (telemetry->file_count > 0))
		{
			text_format(open_name, sizeof(open_name), "%s", telemetry->files[0].name);
		}
	}
	if(open_name[0])
	{
		TelemetryOpen(telemetry, (char*)TRACE_FOLDER, open_name);
	}
}

/** A box at this place of the window, that draws itself and takes the mouse. */
internal_f ui_signal_t
TelemetryCanvas(ui_state_t *ui, char *key, ui_rect_t rect, ui_box_draw_t custom_draw)
{
	ui_box_t *box = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_FloatingX |
	                           UIBoxFlag_FloatingY, key);
	box->fixed_position[UIAxis_X] = rect.x0;
	box->fixed_position[UIAxis_Y] = rect.y0;
	box->pref_size[UIAxis_X] = UIPixels(rect.x1 - rect.x0, 1.0f);
	box->pref_size[UIAxis_Y] = UIPixels(rect.y1 - rect.y0, 1.0f);
	box->background_color = ui->theme.field_background;
	box->border_color = ui->theme.border;
	box->custom_draw = custom_draw;
	return UISignalFromBox(ui, box);
}

internal_f void
TelemetryUpdateGraph(telemetry_t *telemetry, ui_signal_t signal, ui_input_t *input, ui_rect_t rect)
{
	telemetry->hover_frame = TELEMETRY_NO_FRAME;
	b32 b_picking = signal.b_pressed || signal.b_dragging;
	if((!b_picking && !signal.b_hovering) || (telemetry->frame_count == 0))
	{
		return;
	}
	u32 per_bar = 1;
	f32 bar_width = 1.0f;
	TelemetryGraphBars(telemetry, rect.x1 - rect.x0, &per_bar, &bar_width);
	f32 x = input->mouse_x - rect.x0;
	u32 first = (x > 0.0f) ? ((u32)(x / bar_width) * per_bar) : 0;
	if(first >= telemetry->frame_count)
	{
		return; // right of the last one
	}
	u32 frame = TelemetryWorstOf(telemetry, first, per_bar);
	telemetry->hover_frame = frame;
	if(signal.b_pressed || (b_picking && (frame != telemetry->frame)))
	{
		TelemetryPickFrame(telemetry, frame);
	}
}

internal_f void
TelemetryUpdateTimeline(telemetry_t *telemetry, ui_signal_t signal, ui_input_t *input, ui_rect_t rect)
{
	f64 pixels = (f64)(rect.x1 - rect.x0 - TELEMETRY_LABEL_WIDTH);
	if(!telemetry->b_loaded || (pixels <= 0.0))
	{
		return;
	}
	f64 whole = (f64)(telemetry->trace.header->end - telemetry->trace.header->begin);
	f64 length = telemetry->view_end - telemetry->view_begin;
	f64 share = (f64)(input->mouse_x - rect.x0 - TELEMETRY_LABEL_WIDTH) / pixels;
	share = (share < 0.0) ? 0.0 : share;
	if(signal.b_pressed)
	{
		telemetry->drag_view_begin = telemetry->view_begin;
		telemetry->b_measuring = IsKeyPressed(InputKey_Shift);
		if(telemetry->b_measuring)
		{
			telemetry->b_measured = false; // Shift + click: the one there was goes away
			telemetry->measure_begin = telemetry->view_begin + length * share;
		}
	}
	if(telemetry->b_measuring)
	{
		if(signal.b_drag_started)
		{
			telemetry->b_measured = true;
			telemetry->measure_end = telemetry->view_begin + length * ((share > 1.0) ? 1.0 : share);
		}
		telemetry->b_measuring = signal.b_pressed || signal.b_dragging;
	}
	else if(signal.b_drag_started)
	{
		telemetry->view_begin = telemetry->drag_view_begin - (f64)signal.drag_delta_x * length / pixels;
	}
	else if(signal.b_clicked)
	{
		// What was under the mouse in the last UI frame.
		u32 name = telemetry->hover ? telemetry->hover->name : 0;
		TelemetryMark(telemetry, (name == telemetry->marked_name) ? 0 : name, false);
	}
	else if(signal.b_hovering && (input->wheel != 0.0f))
	{
		// What is under the mouse stays under it.
		f64 factor = 1.0 - 0.2 * (f64)input->wheel;
		factor = (factor < 0.25) ? 0.25 : ((factor > 4.0) ? 4.0 : factor);
		f64 shortest = (f64)telemetry->trace.header->cpu_frequency / 1.0e6; // a microsecond
		f64 new_length = length * factor;
		new_length = (new_length < shortest) ? shortest : new_length;
		new_length = (new_length > whole) ? whole : new_length;
		telemetry->view_begin += (length - new_length) * share;
		length = new_length;
	}
	telemetry->view_begin = (telemetry->view_begin > whole - length) ? (whole - length) : telemetry->view_begin;
	telemetry->view_begin = (telemetry->view_begin < 0.0) ? 0.0 : telemetry->view_begin;
	telemetry->view_end = telemetry->view_begin + ((length > 1.0) ? length : 1.0);
}

/** Upper or lower case, it is the same letter. */
internal_f b32
TelemetryNameHas(char *name, char *piece)
{
	u32 name_length = cstr_size(name);
	u32 length = cstr_size(piece);
	for(u32 at = 0;
		at + length <= name_length;
		++at)
	{
		u32 same = 0;
		while(same < length)
		{
			char a = name[at + same];
			char b = piece[same];
			a = ((a >= 'A') && (a <= 'Z')) ? (char)(a + 32) : a;
			b = ((b >= 'A') && (b <= 'Z')) ? (char)(b + 32) : b;
			if(a != b)
			{
				break;
			}
			++same;
		}
		if(same == length)
		{
			return true;
		}
	}
	return false;
}

/** The counters of the frame picked. A click on one: the graph shows it. */
internal_f void
TelemetryBuildCounters(telemetry_t *telemetry, ui_state_t *ui, ui_rect_t rect, font_t *mono_font)
{
	UIPanelBegin(ui, "Counters###counters", rect);
	UIPushFont(ui, mono_font);
	for(u32 idx = 0;
		idx < telemetry->counter_count;
		++idx)
	{
		telemetry_counter_t *counter = &telemetry->counters[idx];
		char text[128];
		text_format(text, sizeof(text), "%-23s %9u###counter_%u", telemetry->trace.names[counter->name], counter->value, counter->name);
		ui_box_t *row = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawText | UIBoxFlag_DrawHotEffects,
		                           text);
		row->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);
		row->background_color = ui->theme.panel_background;
		b32 b_marked = (counter->name == telemetry->marked_name);
		row->text_color = b_marked ? ui->theme.accent : ui->theme.text;
		if(UISignalFromBox(ui, row).b_clicked)
		{
			TelemetryMark(telemetry, b_marked ? 0 : counter->name, true);
		}
	}
	UIPopFont(ui);
	UIPanelEnd(ui);
}

internal_f void
TelemetryBuildTable(telemetry_t *telemetry, ui_state_t *ui, ui_rect_t rect, font_t *mono_font)
{
	char title[256];
	u64 frame_time = 0;
	if(telemetry->frame < telemetry->frame_count)
	{
		telemetry_frame_t *frame = &telemetry->frames[telemetry->frame];
		frame_time = (frame->whole > frame->gpu) ? frame->whole : frame->gpu;
		text_format(title, sizeof(title), "Frame %u: %.2f ms, worked", frame->number, TelemetryMs(telemetry, frame->whole));
		for(u32 thread = 0;
			thread < telemetry->trace.header->thread_count;
			++thread)
		{
			telemetry_frame_thread_t *cut = &frame->threads[thread];
			u32 length = cstr_size(title);
			if(cut->end_event > 0)
			{
				text_format(title + length, sizeof(title) - length, "   %s %.2f ms", telemetry->trace.threads[thread].name,
				            TelemetryMs(telemetry, cut->end - cut->begin - cut->wait));
			}
		}
		u32 length = cstr_size(title);
		text_format(title + length, sizeof(title) - length, "###functions");
	}
	else
	{
		text_format(title, sizeof(title), "Functions###functions");
	}

	UIPanelBegin(ui, title, rect);
	UIRowBegin(ui, "");
	UILabel(ui, "Sort by");
	for(u32 idx = 0;
		idx < (ArrayCount(k_telemetry_sorts));
		++idx)
	{
		ui_signal_t button = UIButton(ui, k_telemetry_sorts[idx].button);
		if(telemetry->sort == k_telemetry_sorts[idx].sort)
		{
			button.box->text_color = ui->theme.accent;
		}
		if(button.b_clicked)
		{
			telemetry->sort = k_telemetry_sorts[idx].sort;
			TelemetrySortStats(telemetry);
		}
		UISpacer(ui, 4.0f);
	}
	UISpacer(ui, 12.0f);
	if(UITextField(ui, "Find###find", telemetry->find, cstr_size(telemetry->find)).b_committed)
	{
		u32 find_length = 0;
		char *find = UIEditText(ui, &find_length);
		find_length = (find_length < TELEMETRY_FIND_MAX) ? find_length : (TELEMETRY_FIND_MAX - 1);
		bytes_copy(telemetry->find, find, find_length);
		telemetry->find[find_length] = 0;
	}
	if(telemetry->find[0])
	{
		UISpacer(ui, 4.0f);
		if(UIButton(ui, "All").b_clicked)
		{
			telemetry->find[0] = 0;
		}
	}
	UIRowEnd(ui);

	UIPushFont(ui, mono_font);
	char text[256];
	text_format(text, sizeof(text), "%-34s %-8s %6s %10s %10s %10s %7s %9s###header", "Function", "Thread", "Calls", "Own ms",
	            "Total ms", "Max ms", "Frame", "GB/s");
	UILabel(ui, text).box->text_color = ui->theme.text_weak;
	for(u32 idx = 0;
		idx < telemetry->stat_count;
		++idx)
	{
		telemetry_stat_t *stat = &telemetry->stats[idx];
		if(!TelemetryNameHas(telemetry->trace.names[stat->name], telemetry->find))
		{
			continue;
		}
		f64 total_ms = TelemetryMs(telemetry, stat->total);
		char speed[32] = "";
		if((stat->bytes > 0) && (total_ms > 0.0))
		{
			text_format(speed, sizeof(speed), "%.3f", ((f64)stat->bytes / (1024.0 * 1024.0 * 1024.0)) / (total_ms / 1000.0));
		}
		f64 share = (frame_time > 0) ? (100.0 * (f64)stat->total / (f64)frame_time) : 0.0;
		text_format(text, sizeof(text), "%-34s %-8s %6u %10.4f %10.4f %10.4f %6.1f%% %9s###stat_%u_%u",
		            telemetry->trace.names[stat->name], telemetry->trace.threads[stat->thread].name, stat->calls,
		            TelemetryMs(telemetry, stat->own), total_ms, TelemetryMs(telemetry, stat->max), share, speed, stat->thread,
		            stat->name);
		ui_box_t *row = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawText | UIBoxFlag_DrawHotEffects,
		                           text);
		row->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);
		row->background_color = ui->theme.panel_background;
		row->text_color = (stat->name == telemetry->marked_name) ? ui->theme.accent :
			((stat->kind == TraceKind_Work) ? ui->theme.text : ui->theme.text_weak);
		if(UISignalFromBox(ui, row).b_clicked)
		{
			TelemetryMark(telemetry, (telemetry->marked_name == stat->name) ? 0 : stat->name, false);
		}
	}
	UIPopFont(ui);
	UIPanelEnd(ui);
}

global_f void
TelemetryUpdate(telemetry_t *telemetry, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font,
                font_t *mono_font)
{
	TRACE(TelemetryUpdate);
	if((input->window_width <= 0.0f) || (input->window_height <= 0.0f))
	{
		return; // minimized
	}
	g_telemetry_drawn = telemetry;
	telemetry->font = font;
	telemetry->mouse_x = input->mouse_x;
	telemetry->mouse_y = input->mouse_y;

	UIBeginFrame(ui, input, draw);
	UIPushFont(ui, font);
	UIPushTextPadding(ui, 4.0f);

	if(!UIWantsKeyboard(ui) && (telemetry->frame_count > 0))
	{
		if(IsKeyJustPressed(InputKey_Left) && (telemetry->frame > 0))
		{
			TelemetryPickFrame(telemetry, telemetry->frame - 1);
		}
		if(IsKeyJustPressed(InputKey_Right) && (telemetry->frame + 1 < telemetry->frame_count))
		{
			TelemetryPickFrame(telemetry, telemetry->frame + 1);
		}
		if(IsKeyJustPressed(InputKey_F))
		{
			TelemetryViewFrame(telemetry);
		}
	}

	// Nothing of the (empty) level behind.
	ui_box_t *background = UIBuildBox(ui, UIBoxFlag_DrawBackground | UIBoxFlag_FloatingX | UIBoxFlag_FloatingY, "");
	background->pref_size[UIAxis_X] = UIPixels(input->window_width, 1.0f);
	background->pref_size[UIAxis_Y] = UIPixels(input->window_height, 1.0f);
	background->background_color = UI_COLOR(17, 17, 21, 255);

	f32 right = input->window_width - TELEMETRY_MARGIN;
	f32 table_top = input->window_height * (1.0f - TELEMETRY_TABLE_SHARE);
	ui_rect_t graph = { TELEMETRY_MARGIN, TELEMETRY_TOP, right, TELEMETRY_TOP + TELEMETRY_GRAPH_HEIGHT };
	ui_rect_t timeline = { TELEMETRY_MARGIN, graph.y1 + TELEMETRY_MARGIN, right, table_top - TELEMETRY_MARGIN };
	ui_rect_t table = { TELEMETRY_MARGIN, table_top, right, input->window_height - TELEMETRY_MARGIN };

	TelemetryBuildFilePanel(telemetry, ui, input->window_width);
	TelemetryUpdateGraph(telemetry, TelemetryCanvas(ui, "###graph", graph, TelemetryDrawGraph), input, graph);
	if(timeline.y1 > timeline.y0)
	{
		ui_signal_t signal = TelemetryCanvas(ui, "###timeline", timeline, TelemetryDrawTimeline);
		TelemetryUpdateTimeline(telemetry, signal, input, timeline);
		telemetry->b_mouse_in_timeline = signal.b_hovering;
	}
	else
	{
		telemetry->b_mouse_in_timeline = false;
		telemetry->hover = 0;
	}
	if((telemetry->counter_count > 0) && (right - TELEMETRY_MARGIN > TELEMETRY_COUNTERS_WIDTH * 2.0f))
	{
		ui_rect_t counters = table;
		counters.x0 = counters.x1 - TELEMETRY_COUNTERS_WIDTH;
		table.x1 = counters.x0 - TELEMETRY_MARGIN;
		TelemetryBuildCounters(telemetry, ui, counters, mono_font);
	}
	TelemetryBuildTable(telemetry, ui, table, mono_font);

	UIPopTextPadding(ui);
	UIPopFont(ui);
	UIEndFrame(ui);
	telemetry_tooltip_t tooltip = {};
	if(telemetry->hover)
	{
		TelemetryCallTooltip(telemetry, &tooltip);
	}
	else if(telemetry->hover_frame != TELEMETRY_NO_FRAME)
	{
		TelemetryFrameTooltip(telemetry, &tooltip);
	}
	if(tooltip.count > 0)
	{
		TelemetryDrawTooltip(&tooltip, draw, input, font);
	}
}

/////////////////////
//// As a tool

global telemetry_t g_telemetry;

global_f void
TelemetryToolInit(engine_t *engine, memory_manager_t *memory)
{
	TelemetryInit(&g_telemetry, MemoryManagerRequest(memory, TelemetrySandbox_Frames),
	              MemoryManagerRequest(memory, TelemetrySandbox_File), &g_memory.transient);
	TelemetryFindFiles(&g_telemetry, (char*)TRACE_FOLDER);
	if(g_telemetry.file_count > 0)
	{
		TelemetryOpen(&g_telemetry, (char*)TRACE_FOLDER, g_telemetry.files[0].name);
	}
}

global_f void
TelemetryToolUpdate(editor_tool_frame_t *frame)
{
	TelemetryUpdate(&g_telemetry, frame->ui, frame->input, frame->draw, frame->font, frame->mono_font);
}

#endif // WITH_EDITOR
