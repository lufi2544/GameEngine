/* date = December 20th 2026 */

static const perf_section_desc_t k_perf_sections[] =
{
	{ PerfSection_Frame,     "Frame",     PerfSource_EngineFrame, { 0 } },
	{ PerfSection_Game,      "Game",      PerfSource_Scopes,      { "EngineGameUpdate", 0 } },
	{ PerfSection_Animation, "Animation", PerfSource_Scopes,      { "AnimationsManagerUpdate", 0 } },
	{ PerfSection_UI,        "UI",        PerfSource_Scopes,      { "EngineProcessGameUI", 0 } },
	{ PerfSection_RenderCPU, "RenderCPU", PerfSource_RenderFrame, { 0 } },
	{ PerfSection_GPU,       "GPU",       PerfSource_GPUFrame,    { 0 } },
};
static_assert((ArrayCount(k_perf_sections)) == PerfSection_Num, "A row per perf section, in enum order");

global_f perf_section_desc_t*
PerfSectionDesc(u32 section)
{
	return (section < PerfSection_Num) ? (perf_section_desc_t*)&k_perf_sections[section] : 0;
}

global_f b32
PerfBudgetTableRead(perf_budget_table_t *table, perf_budgets_t *theirs, char *path)
{
	*table = {};
	if(!theirs || !theirs->budgets || (theirs->count == 0))
	{
		LOG(LogGameModule, Log, "%s declares no performance budgets", path);
		return true;
	}
	b32 b_seen[PerfSection_Num] = {};
	for(u32 idx = 0;
		idx < theirs->count;
		++idx)
	{
		perf_budget_desc_t *desc = &theirs->budgets[idx];
		perf_section_desc_t *section = PerfSectionDesc(desc->section);
		if(!section)
		{
			LOG(LogGameModule, Error, "%s: performance budget %u is of section %u, which does not exist", path, idx, desc->section);
			*table = {};
			return false;
		}
		if(b_seen[desc->section])
		{
			LOG(LogGameModule, Error, "%s: the performance budget of %s is there twice", path, section->name);
			*table = {};
			return false;
		}
		if((desc->expected_ms <= 0.0f) || (desc->max_ms < desc->expected_ms))
		{
			LOG(LogGameModule, Error, "%s: the performance budget of %s is %.2f expected and %.2f at most: it needs 0 < expected <= most",
			    path, section->name, desc->expected_ms, desc->max_ms);
			*table = {};
			return false;
		}
		b_seen[desc->section] = true;
		table->budgets[desc->section] = *desc;
	}
	for(u32 section = 0;
		section < PerfSection_Num;
		++section)
	{
		if(!b_seen[section])
		{
			LOG(LogGameModule, Error, "%s: no performance budget for %s", path, k_perf_sections[section].name);
			*table = {};
			return false;
		}
	}
	table->b_declared = true;
	return true;
}

/////////////////////
//// Measuring a recording

struct perf_verdict_desc_t
{
	u32 verdict; // enum_perf_verdict
	char *text;
};

static const perf_verdict_desc_t k_perf_verdicts[] =
{
	{ PerfVerdict_NotChecked,   "-"             },
	{ PerfVerdict_Ok,           "ok"            },
	{ PerfVerdict_OverExpected, "over expected" },
	{ PerfVerdict_OverMax,      "OVER MAX"      },
	{ PerfVerdict_NotMeasured,  "NOT MEASURED"  },
};
static_assert((ArrayCount(k_perf_verdicts)) == PerfVerdict_Num, "A text per verdict, in enum order");

/* The samples of a section while they are gathered. */
struct perf_samples_t
{
	f32 *ms;
	u32 *frames;   // the frame number of each
	f32 *seconds;  // when each began, from the start of the recording
	u32 count;
	u32 capacity;
	b32 b_seen;    // its zone was recorded at least once
};

internal_f u32
PerfThreadIndex(trace_file_t *trace, char *name)
{
	for(u32 idx = 0;
		idx < trace->header->thread_count;
		++idx)
	{
		if(cstr_compare(trace->threads[idx].name, name))
		{
			return idx;
		}
	}
	return TRACE_MAX_THREADS;
}

internal_f void
PerfSamplesAdd(perf_samples_t *samples, f32 ms, u32 frame, f32 seconds)
{
	if(samples->count < samples->capacity)
	{
		samples->frames[samples->count] = frame;
		samples->seconds[samples->count] = seconds;
		samples->ms[samples->count++] = ms;
	}
}

/* Whether a name index is one of a section's zones. */
internal_f b32
PerfSectionHasName(u32 *names, u32 count, u32 name)
{
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		if(names[idx] == name)
		{
			return true;
		}
	}
	return false;
}

/* The frames of one thread: each section measured from it gets a sample per frame numbered first_frame or later. */
internal_f void
PerfCutThread(trace_file_t *trace, u32 thread, u32 first_frame, perf_samples_t *samples, u32 source)
{
	f64 ms_per_tick = 1000.0 / (f64)trace->header->cpu_frequency;
	trace_event_t *events = trace->events[thread];
	u32 count = trace->threads[thread].event_count;

	// The zones of the sections measured by zones, as name indices of this file.
	u32 names[PerfSection_Num][PERF_SECTION_SCOPES_MAX] = {};
	u32 name_count[PerfSection_Num] = {};
	for(u32 section = 0;
		(source == PerfSource_EngineFrame) && (section < PerfSection_Num);
		++section)
	{
		if(k_perf_sections[section].source != PerfSource_Scopes)
		{
			continue;
		}
		for(u32 scope = 0;
			(scope < PERF_SECTION_SCOPES_MAX) && k_perf_sections[section].scopes[scope];
			++scope)
		{
			for(u32 name = 1;
				name < TRACE_MAX_NAMES;
				++name)
			{
				if(trace->names[name] && cstr_compare(trace->names[name], k_perf_sections[section].scopes[scope]))
				{
					names[section][name_count[section]++] = name;
					break;
				}
			}
		}
	}

	u32 first = 0; // after the last frame
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		trace_event_t *frame = &events[idx];
		if(frame->kind != TraceKind_Frame)
		{
			continue;
		}
		// What ended after the last frame but began before this one is of nobody.
		while((first < idx) && (events[first].begin < frame->begin))
		{
			++first;
		}
		// Backwards, the outer ones come first: one inside another one already counted is not counted again.
		u64 wait = 0;
		u64 wait_outer_begin = frame->end + 1;
		u64 scope_time[PerfSection_Num] = {};
		u64 scope_outer_begin[PerfSection_Num];
		for(u32 section = 0;
			section < PerfSection_Num;
			++section)
		{
			scope_outer_begin[section] = frame->end + 1;
		}
		for(u32 inner = idx;
			inner > first;
			--inner)
		{
			trace_event_t *event = &events[inner - 1];
			if((event->kind == TraceKind_Wait) && (event->end <= wait_outer_begin))
			{
				wait += event->end - event->begin;
				wait_outer_begin = event->begin;
			}
			if(event->kind != TraceKind_Work)
			{
				continue;
			}
			for(u32 section = 0;
				section < PerfSection_Num;
				++section)
			{
				if(PerfSectionHasName(names[section], name_count[section], event->name) && (event->end <= scope_outer_begin[section]))
				{
					scope_time[section] += event->end - event->begin;
					scope_outer_begin[section] = event->begin;
					samples[section].b_seen = true;
				}
			}
		}
		first = idx + 1;
		if(frame->value < first_frame)
		{
			continue; // the warm-up
		}

		u64 whole = frame->end - frame->begin;
		wait = (wait > whole) ? whole : wait;
		f32 seconds = (f32)((f64)(frame->begin - trace->header->begin) / (f64)trace->header->cpu_frequency);
		for(u32 section = 0;
			section < PerfSection_Num;
			++section)
		{
			u32 its_source = k_perf_sections[section].source;
			if(its_source == source)
			{
				u64 time = (source == PerfSource_GPUFrame) ? whole : (whole - wait);
				samples[section].b_seen = true;
				PerfSamplesAdd(&samples[section], (f32)((f64)time * ms_per_tick), frame->value, seconds);
			}
			else if((its_source == PerfSource_Scopes) && (source == PerfSource_EngineFrame))
			{
				PerfSamplesAdd(&samples[section], (f32)((f64)scope_time[section] * ms_per_tick), frame->value, seconds);
			}
		}
	}
}

/** The smallest first (shell sort). */
internal_f void
PerfSortMs(f32 *ms, u32 count)
{
	for(u32 gap = count / 2;
		gap > 0;
		gap /= 2)
	{
		for(u32 idx = gap;
			idx < count;
			++idx)
		{
			f32 value = ms[idx];
			u32 at = idx;
			while((at >= gap) && (ms[at - gap] > value))
			{
				ms[at] = ms[at - gap];
				at -= gap;
			}
			ms[at] = value;
		}
	}
}

/* The first frame number of the engine thread that begins warmup_seconds after its first frame; 0 if none. Its frame count too. */
internal_f u32
PerfFirstMeasuredFrame(trace_file_t *trace, u32 engine, f32 warmup_seconds, u32 *out_frames)
{
	u64 start = 0;
	b32 b_start = false;
	u32 first = 0;
	*out_frames = 0;
	u64 warmup = (u64)((f64)warmup_seconds * (f64)trace->header->cpu_frequency);
	for(u32 idx = 0;
		idx < trace->threads[engine].event_count;
		++idx)
	{
		trace_event_t *event = &trace->events[engine][idx];
		if(event->kind != TraceKind_Frame)
		{
			continue;
		}
		if(!b_start)
		{
			start = event->begin;
			b_start = true;
		}
		if(event->begin - start >= warmup)
		{
			first = (first == 0) ? event->value : first;
			++*out_frames;
		}
	}
	return first;
}

/* Verdicts against the budgets, and how many frames of each section are over its most. */
internal_f void
PerfCheckSections(perf_report_t *report, perf_samples_t *samples, perf_budget_table_t *table)
{
	report->b_budgets = table && table->b_declared;
	report->b_passed = report->b_budgets;
	for(u32 section = 0;
		section < PerfSection_Num;
		++section)
	{
		perf_section_result_t *result = &report->sections[section];
		if(!report->b_budgets)
		{
			result->verdict = PerfVerdict_NotChecked;
			continue;
		}
		perf_budget_desc_t *budget = &table->budgets[section];
		result->expected_ms = budget->expected_ms;
		result->max_ms = budget->max_ms;
		for(u32 idx = 0;
			idx < samples[section].count;
			++idx)
		{
			result->over_count += (samples[section].ms[idx] > budget->max_ms) ? 1 : 0;
		}
		if(result->frame_count == 0)
		{
			result->verdict = PerfVerdict_NotMeasured;
		}
		else if(result->over_count > 0)
		{
			result->verdict = PerfVerdict_OverMax;
		}
		else if(result->average_ms > budget->expected_ms)
		{
			result->verdict = PerfVerdict_OverExpected;
		}
		else
		{
			result->verdict = PerfVerdict_Ok;
		}
		report->b_passed = report->b_passed && (result->verdict != PerfVerdict_NotMeasured) && (result->verdict != PerfVerdict_OverMax);
		report->over_count += result->over_count;
	}
}

global_f b32
PerfBudgetMeasure(arena_t *arena, arena_t *scratch_arena, trace_file_t *trace, perf_budget_table_t *table, f32 warmup_seconds,
                  perf_report_t *out_report)
{
	*out_report = {};
	out_report->b_release = trace->header->b_release;
	u32 engine = PerfThreadIndex(trace, (char*)TRACE_THREAD_ENGINE);
	if(engine == TRACE_MAX_THREADS)
	{
		return false;
	}
	// The warm-up by time on the engine thread; the other threads, from the same frame number.
	u32 frames = 0;
	u32 first_frame = PerfFirstMeasuredFrame(trace, engine, warmup_seconds, &frames);
	if(frames == 0)
	{
		return false;
	}

	SCRATCH_ARENA(scratch_arena);
	perf_samples_t samples[PerfSection_Num] = {};
	u32 capacity = frames + 8; // the other threads have about as many
	// push_size asserts when the arena is full: checked first, it fails softly.
	u64 samples_size = (u64)PerfSection_Num * capacity * (sizeof(f32) + sizeof(u32) + sizeof(f32)) + 64;
	if(temp_arena->used + samples_size > temp_arena->size)
	{
		LOG(LogEngine, Error, "PerfBudgetMeasure: no room in the scratch arena for the samples of %u frames", frames);
		return false;
	}
	for(u32 section = 0;
		section < PerfSection_Num;
		++section)
	{
		perf_samples_t *it = &samples[section];
		it->ms = push_array(temp_arena, capacity, f32);
		it->frames = push_array(temp_arena, capacity, u32);
		it->seconds = push_array(temp_arena, capacity, f32);
		it->capacity = capacity;
	}

	PerfCutThread(trace, engine, first_frame, samples, PerfSource_EngineFrame);
	u32 render = PerfThreadIndex(trace, (char*)TRACE_THREAD_RENDER);
	if(render < TRACE_MAX_THREADS)
	{
		PerfCutThread(trace, render, first_frame, samples, PerfSource_RenderFrame);
	}
	u32 gpu = PerfThreadIndex(trace, (char*)TRACE_THREAD_GPU);
	if(gpu < TRACE_MAX_THREADS)
	{
		PerfCutThread(trace, gpu, first_frame, samples, PerfSource_GPUFrame);
	}

	perf_samples_t *engine_frames = &samples[PerfSection_Frame];
	out_report->frame_count = engine_frames->count;
	if(engine_frames->count > 0)
	{
		out_report->seconds = engine_frames->seconds[engine_frames->count - 1] - engine_frames->seconds[0];
	}
	for(u32 section = 0;
		section < PerfSection_Num;
		++section)
	{
		perf_samples_t *it = &samples[section];
		perf_section_result_t *result = &out_report->sections[section];
		if(!it->b_seen || (it->count == 0))
		{
			continue;
		}
		f64 total = 0.0;
		for(u32 idx = 0;
			idx < it->count;
			++idx)
		{
			total += it->ms[idx];
			if(it->ms[idx] > result->worst_ms)
			{
				result->worst_ms = it->ms[idx];
				result->worst_frame = it->frames[idx];
			}
		}
		result->frame_count = it->count;
		result->average_ms = (f32)(total / (f64)it->count);
	}
	PerfCheckSections(out_report, samples, table);

	// The frames over, exactly them, before the samples are sorted for the p99.
	u64 overs_size = (u64)out_report->over_count * sizeof(perf_over_t);
	if((out_report->over_count > 0) && (arena->used + overs_size > arena->size))
	{
		LOG(LogEngine, Error, "PerfBudgetMeasure: no room in the arena for the %u frames over budget", out_report->over_count);
		return false;
	}
	if(out_report->over_count > 0)
	{
		out_report->overs = (perf_over_t*)push_size(arena, overs_size);
		u32 at = 0;
		for(u32 section = 0;
			section < PerfSection_Num;
			++section)
		{
			perf_samples_t *it = &samples[section];
			f32 max_ms = out_report->sections[section].max_ms;
			for(u32 idx = 0;
				(out_report->sections[section].over_count > 0) && (idx < it->count);
				++idx)
			{
				if(it->ms[idx] > max_ms)
				{
					perf_over_t *over = &out_report->overs[at++];
					over->section = section;
					over->frame = it->frames[idx];
					over->seconds = it->seconds[idx];
					over->ms = it->ms[idx];
				}
			}
		}
	}

	for(u32 section = 0;
		section < PerfSection_Num;
		++section)
	{
		perf_samples_t *it = &samples[section];
		if(out_report->sections[section].frame_count == 0)
		{
			continue;
		}
		PerfSortMs(it->ms, it->count);
		u32 p99 = (99 * it->count + 99) / 100; // ceil(0.99 n): 99 % of the frames took this or less
		out_report->sections[section].p99_ms = it->ms[(p99 > 0) ? (p99 - 1) : 0];
	}
	return true;
}

global_f void
PerfBudgetWriteReport(perf_report_t *report, char *out, u32 capacity)
{
	u32 used = text_format(out, capacity, (char*)"%.1f seconds measured, %u frames, %s build%s\n%-10s %8s %8s %8s %9s %8s %6s  %s\n",
	                       report->seconds, report->frame_count, report->b_release ? "release" : "DEBUG",
	                       report->b_budgets ? "" : ", NO BUDGETS", "section", "average", "p99", "worst", "expected", "most", "over",
	                       "verdict");
	for(u32 section = 0;
		(section < PerfSection_Num) && (used < capacity);
		++section)
	{
		perf_section_result_t *result = &report->sections[section];
		used += text_format(out + used, capacity - used, (char*)"%-10s %8.3f %8.3f %8.3f %9.2f %8.2f %6u  %s\n", k_perf_sections[section].name,
		                    result->average_ms, result->p99_ms, result->worst_ms, result->expected_ms, result->max_ms, result->over_count,
		                    k_perf_verdicts[result->verdict % PerfVerdict_Num].text);
	}
	if((report->over_count == 0) || (used >= capacity))
	{
		return;
	}
	used += text_format(out + used, capacity - used, (char*)"Frames over budget (%u):\n", report->over_count);
	for(u32 idx = 0;
		idx < report->over_count;
		++idx)
	{
		perf_over_t *over = &report->overs[idx];
		char line[128];
		u32 length = text_format(line, sizeof(line), (char*)"  %-10s frame %6u at %7.2f s: %7.3f ms (most %.2f)\n",
		                         k_perf_sections[over->section].name, over->frame, over->seconds, over->ms,
		                         report->sections[over->section].max_ms);
		// The last lines that do not fit: how many.
		if(used + length + 32 >= capacity)
		{
			text_format(out + used, capacity - used, (char*)"  ... and %u more\n", report->over_count - idx);
			return;
		}
		bytes_copy(out + used, line, length);
		used += length;
		out[used] = 0;
	}
}
