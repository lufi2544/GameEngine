/* date = December 19th 2026 */

/* perf_overlay.h. */

struct perf_line_desc_t
{
	u32 line;         // enum_perf_line
	char *name;
	ui_color_t color;
};

static const perf_line_desc_t k_perf_lines[] =
{
	{ PerfLine_Frame,  "Frame",  UI_COLOR(235, 235, 235, 255) },
	{ PerfLine_CPU,    "CPU",    UI_COLOR(110, 220, 120, 255) },
	{ PerfLine_Render, "Render", UI_COLOR(90, 170, 255, 255)  },
	{ PerfLine_GPU,    "GPU",    UI_COLOR(255, 170, 60, 255)  },
};
static_assert((ArrayCount(k_perf_lines)) == PerfLine_Num, "Every line of the overlay needs its row, in enum order");

global_f f32
PerfOverlayBudgetMs(perf_overlay_t *overlay)
{
	return (overlay->budget_ms > 0.0f) ? overlay->budget_ms : PERF_OVERLAY_DEFAULT_BUDGET_MS;
}

global_f void
PerfOverlayFrameBegin(perf_overlay_t *overlay, f64 now_ms)
{
	overlay->frame_ms = (overlay->frame_begin_ms > 0.0) ? (f32)(now_ms - overlay->frame_begin_ms) : 0.0f;
	overlay->frame_begin_ms = now_ms;
}

global_f void
PerfOverlayFrameEnd(perf_overlay_t *overlay, f64 now_ms, f32 gpu_ms)
{
	if(overlay->frame_begin_ms <= 0.0)
	{
		return; // a run that does not begin its frames (a tool)
	}
	u32 render_us = PlatformLoadAcquire(&overlay->render_work_us);
	f32 values[PerfLine_Num];
	values[PerfLine_Frame] = overlay->frame_ms;
	values[PerfLine_CPU] = (f32)(now_ms - overlay->frame_begin_ms);
	values[PerfLine_Render] = render_us ? ((f32)(render_us - 1) / 1000.0f) : -1.0f;
	values[PerfLine_GPU] = overlay->b_open ? gpu_ms : -1.0f;
	PerfOverlayPush(overlay, values);
}

global_f void
PerfOverlayRenderWork(perf_overlay_t *overlay, f32 ms)
{
	u32 us = (ms > 0.0f) ? (u32)(ms * 1000.0f) : 0;
	PlatformStoreRelease(&overlay->render_work_us, us + 1);
}

global_f void
PerfOverlayPush(perf_overlay_t *overlay, f32 *values)
{
	for(u32 line = 0;
		line < PerfLine_Num;
		++line)
	{
		overlay->samples[overlay->next][line] = values[line];
	}
	overlay->next = (overlay->next + 1) % PERF_OVERLAY_SAMPLES;
	if(overlay->count < PERF_OVERLAY_SAMPLES)
	{
		++overlay->count;
	}
}

global_f f32*
PerfOverlaySample(perf_overlay_t *overlay, u32 age)
{
	if(age >= overlay->count)
	{
		return 0;
	}
	u32 index = (overlay->next + PERF_OVERLAY_SAMPLES - 1 - age) % PERF_OVERLAY_SAMPLES;
	return overlay->samples[index];
}

global_f f32
PerfOverlayAverage(perf_overlay_t *overlay, u32 line, u32 frames)
{
	f32 sum = 0.0f;
	u32 measured = 0;
	for(u32 age = 0;
		age < frames;
		++age)
	{
		f32 *sample = PerfOverlaySample(overlay, age);
		if(!sample)
		{
			break;
		}
		if(sample[line] >= 0.0f)
		{
			sum += sample[line];
			++measured;
		}
	}
	return measured ? (sum / (f32)measured) : -1.0f;
}

global_f f32
PerfOverlayScaleMs(perf_overlay_t *overlay)
{
	f32 highest = 0.0f;
	for(u32 age = 0;
		age < overlay->count;
		++age)
	{
		f32 *sample = PerfOverlaySample(overlay, age);
		for(u32 line = 0;
			line < PerfLine_Num;
			++line)
		{
			highest = (sample[line] > highest) ? sample[line] : highest;
		}
	}
	f32 scale = highest * 1.1f;
	f32 min_scale = 2.0f * PerfOverlayBudgetMs(overlay);
	scale = (scale > min_scale) ? scale : min_scale;
	return (scale < PERF_OVERLAY_MAX_SCALE_MS) ? scale : PERF_OVERLAY_MAX_SCALE_MS;
}

/** A number in ms (< 0: not measured), right aligned at right. */
internal_f void
PerfOverlayEmitMs(ui_draw_list_t *list, font_t *font, f32 right, f32 y, f32 ms, ui_color_t color)
{
	char text[16];
	u32 length = (ms >= 0.0f) ? text_format(text, sizeof(text), "%.2f", ms) : text_format(text, sizeof(text), "--");
	FontEmit(list, font, right - FontTextWidth(font, text, length), y, text, length, color);
}

global_f void
PerfOverlayDraw(perf_overlay_t *overlay, ui_draw_list_t *list, font_t *font, u32 window_width, u32 window_height)
{
	f32 x0 = ((f32)window_width > PERF_OVERLAY_WIDTH) ? F32Floor(((f32)window_width - PERF_OVERLAY_WIDTH) * 0.5f) : 0.0f;
	f32 y0 = PERF_OVERLAY_MARGIN;
	ui_rect_t panel = { x0, y0, x0 + PERF_OVERLAY_WIDTH, y0 + PERF_OVERLAY_HEIGHT };
	ui_color_t weak = UI_COLOR(160, 160, 160, 255);

	// On top of whatever the editor left: the whole window.
	UIDrawSetClip(list, { 0.0f, 0.0f, (f32)window_width, (f32)window_height });
	UIDrawRect(list, panel, UI_COLOR(0, 0, 0, 153));
	ui_color_t border = UI_COLOR(255, 255, 255, 50);
	UIDrawRect(list, { panel.x0, panel.y0, panel.x1, panel.y0 + 1.0f }, border);
	UIDrawRect(list, { panel.x0, panel.y1 - 1.0f, panel.x1, panel.y1 }, border);
	UIDrawRect(list, { panel.x0, panel.y0, panel.x0 + 1.0f, panel.y1 }, border);
	UIDrawRect(list, { panel.x1 - 1.0f, panel.y0, panel.x1, panel.y1 }, border);

	// The legend: a header, then each line's name, its newest value and its average.
	f32 line_height = FontLineHeight(font);
	f32 name_x = x0 + PERF_OVERLAY_PADDING;
	f32 now_right = x0 + PERF_OVERLAY_LEGEND_WIDTH - 54.0f;
	f32 average_right = x0 + PERF_OVERLAY_LEGEND_WIDTH - PERF_OVERLAY_PADDING;
	f32 y = y0 + PERF_OVERLAY_PADDING;
	FontEmit(list, font, name_x, y, (char*)"ms", 2, weak);
	FontEmit(list, font, now_right - FontTextWidth(font, (char*)"now", 3), y, (char*)"now", 3, weak);
	FontEmit(list, font, average_right - FontTextWidth(font, (char*)"avg", 3), y, (char*)"avg", 3, weak);
	f32 *newest = PerfOverlaySample(overlay, 0);
	for(u32 idx = 0;
		idx < ArrayCount(k_perf_lines);
		++idx)
	{
		perf_line_desc_t *desc = (perf_line_desc_t*)&k_perf_lines[idx]; // k_ tables are the only const
		y += line_height;
		FontEmit(list, font, name_x, y, desc->name, cstr_size(desc->name), desc->color);
		PerfOverlayEmitMs(list, font, now_right, y, newest ? newest[desc->line] : -1.0f, desc->color);
		PerfOverlayEmitMs(list, font, average_right, y, PerfOverlayAverage(overlay, desc->line, PERF_OVERLAY_AVERAGE_FRAMES),
		                  desc->color);
	}

	// The graph: the newest sample at the right, the budget of a frame marked.
	ui_rect_t graph = { x0 + PERF_OVERLAY_LEGEND_WIDTH, y0 + PERF_OVERLAY_PADDING, panel.x1 - PERF_OVERLAY_PADDING,
	                    panel.y1 - PERF_OVERLAY_PADDING };
	UIDrawRect(list, graph, UI_COLOR(255, 255, 255, 15));
	f32 scale_ms = PerfOverlayScaleMs(overlay);
	f32 graph_height = graph.y1 - graph.y0;
	f32 budget_y = graph.y1 - graph_height * (PerfOverlayBudgetMs(overlay) / scale_ms);
	UIDrawRect(list, { graph.x0, F32Floor(budget_y), graph.x1, F32Floor(budget_y) + 1.0f }, UI_COLOR(255, 90, 90, 160));
	char scale_text[16];
	u32 scale_length = text_format(scale_text, sizeof(scale_text), "%u", (u32)(scale_ms + 0.5f));
	FontEmit(list, font, graph.x1 - 2.0f - FontTextWidth(font, scale_text, scale_length), graph.y0, scale_text, scale_length, weak);

	// Each line, one segment per sample: from the height of the one before to its own, as thick as the line. Not measured:
	// a gap.
	f32 step = (graph.x1 - graph.x0) / (f32)(PERF_OVERLAY_SAMPLES - 1);
	f32 half = PERF_OVERLAY_LINE_PIXELS * 0.5f;
	for(u32 idx = 0;
		idx < ArrayCount(k_perf_lines);
		++idx)
	{
		perf_line_desc_t *desc = (perf_line_desc_t*)&k_perf_lines[idx];
		for(u32 age = 0;
			age + 1 < overlay->count;
			++age)
		{
			f32 now_ms = PerfOverlaySample(overlay, age)[desc->line];
			f32 before_ms = PerfOverlaySample(overlay, age + 1)[desc->line];
			if((now_ms < 0.0f) || (before_ms < 0.0f))
			{
				continue;
			}
			f32 now_y = graph.y1 - graph_height * (now_ms / scale_ms);
			f32 before_y = graph.y1 - graph_height * (before_ms / scale_ms);
			f32 top = ((now_y < before_y) ? now_y : before_y) - half;
			f32 bottom = ((now_y > before_y) ? now_y : before_y) + half;
			top = (top < graph.y0) ? graph.y0 : top;
			bottom = (bottom > graph.y1) ? graph.y1 : bottom;
			f32 right = graph.x1 - step * (f32)age;
			UIDrawRect(list, { right - step, top, right, bottom }, desc->color);
		}
	}
}
