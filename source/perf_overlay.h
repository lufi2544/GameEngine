/* date = December 19th 2026 */

/* The performance overlay (F3, the editor and the game): how long each frame takes, live, like Unreal's stat unit. Four lines
 * that move on frame by frame:
 *   - Frame:  the engine thread, begin to begin (all of it: the work and the waits);
 *   - CPU:    what the engine thread works in a frame, without waiting for the render thread nor for the frame rate;
 *   - Render: what the render thread works, without waiting for the engine nor for the screen (RendererFrameWaitMs);
 *   - GPU:    what the GPU takes for a whole frame (RendererGPUFrameMs), measured only while the overlay is open.
 * Render and GPU come later than the engine's: each sample takes the newest one there is. It is part of engine_t, not a tool:
 * it measures this process. Plan: ../plans/perf_overlay.md. */

#define PERF_OVERLAY_SAMPLES        240     // two seconds at 120 FPS
#define PERF_OVERLAY_WIDTH          400.0f  // the panel, in pixels, at the top in the middle of the window
#define PERF_OVERLAY_HEIGHT         110.0f
#define PERF_OVERLAY_LEGEND_WIDTH   150.0f  // the names and the numbers, on its left; the graph on the rest
#define PERF_OVERLAY_MARGIN         8.0f    // from the top of the window
#define PERF_OVERLAY_PADDING        6.0f
#define PERF_OVERLAY_LINE_PIXELS    1.5f
#define PERF_OVERLAY_DEFAULT_BUDGET_MS (1000.0f / 60.0f) // budget_ms until somebody sets it
// The graph shows at least 0 .. twice the budget of a frame (the budget in the middle); more if a sample is higher,
#define PERF_OVERLAY_MAX_SCALE_MS   100.0f  // up to this: a longer frame (loading a level) is cut at the top, not the rest flat
#define PERF_OVERLAY_AVERAGE_FRAMES 60      // the average next to each line

enum enum_perf_line
{
	PerfLine_Frame,
	PerfLine_CPU,
	PerfLine_Render,
	PerfLine_GPU,

	PerfLine_Num
};

struct perf_overlay_t
{
	b32 b_open;                      // F3 (or --perf): shown, and the GPU measured
	f64 frame_begin_ms;              // engine thread: when this frame began (PlatformNow); 0 = no frame has begun
	f32 frame_ms;                    // the last frame, begin to begin
	f32 samples[PERF_OVERLAY_SAMPLES][PerfLine_Num]; // ms; < 0 = not measured (the GPU, while closed or without timing)
	u32 next;                        // where the next sample goes: the oldest one, once it is full
	u32 count;
	volatile u32 render_work_us;     // the render thread writes it every frame, in µs + 1 (0 = none yet)
	f32 budget_ms;                   // a frame at the target fps (the configuration): the red line. 0 = PERF_OVERLAY_DEFAULT_BUDGET_MS
};

/** The budget of a frame it shows, ms. */
global_f f32
PerfOverlayBudgetMs(perf_overlay_t *overlay);

/** Engine thread, at the start of a frame. */
global_f void
PerfOverlayFrameBegin(perf_overlay_t *overlay, f64 now_ms);

/** Engine thread, at the end of a frame, before waiting for the render thread: this frame's sample. gpu_ms < 0: none. */
global_f void
PerfOverlayFrameEnd(perf_overlay_t *overlay, f64 now_ms, f32 gpu_ms);

/** Render thread, after a frame: how long it worked in it. */
global_f void
PerfOverlayRenderWork(perf_overlay_t *overlay, f32 ms);

/** One more sample (PerfLine_Num values); the oldest goes once there are PERF_OVERLAY_SAMPLES. */
global_f void
PerfOverlayPush(perf_overlay_t *overlay, f32 *values);

/** The sample this many frames ago (0 = the newest), 0 if there is none that old. */
global_f f32*
PerfOverlaySample(perf_overlay_t *overlay, u32 age);

/** The average of a line over its last `frames` measured samples; < 0 if none of them was measured. */
global_f f32
PerfOverlayAverage(perf_overlay_t *overlay, u32 line, u32 frames);

/** The top of the graph, in ms: a bit above the highest sample there is, between PERF_OVERLAY_MIN_SCALE_MS and
 * PERF_OVERLAY_MAX_SCALE_MS. */
global_f f32
PerfOverlayScaleMs(perf_overlay_t *overlay);

/** Engine thread: the panel into the UI drawing list of the frame, on top of what is there (draw it last). It takes neither the
 * mouse nor the keyboard. font: the engine's monospaced one (engine_ui.h). */
global_f void
PerfOverlayDraw(perf_overlay_t *overlay, ui_draw_list_t *list, font_t *font, u32 window_width, u32 window_height);
