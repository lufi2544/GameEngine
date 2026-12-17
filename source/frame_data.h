/* date = February 22nd 2026 9:10 pm */

#include "camera.h"

/* Data of one frame, written by the engine thread and read by the render thread.
 * There are two (frame_pipeline_t::buffers): while the render thread draws frame N from one,
 * the engine thread writes frame N+1 into the other, so they never touch the same copy. */
struct frame_data_t
{
	u32 frame_number;
	
	camera_t camera; // copy of the engine camera at the end of this frame's update
	
	b32 b_debug_grid; // draw the analytic grid overlay (toggled with G)
	
	scene_proxy_t *scene_proxies;
	u32 scene_proxies_num;
};

struct platform_event_t;

struct frame_pipeline_t
{
	frame_data_t buffers[2];
	
	u32 game_index;
	u32 bridge_index;
	u32 render_index;
	
	platform_event_t *engine_event;
	platform_event_t *render_event;
};

