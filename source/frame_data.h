/* date = February 22nd 2026 9:10 pm */

#include "camera.h"
#include "debug_draw.h"
#include "ui_draw.h"
#include "font.h"

/* Data of one frame, written by the engine thread and read by the render thread.
 * There are two (frame_pipeline_t::buffers): while the render thread draws frame N from one,
 * the engine thread writes frame N+1 into the other, so they never touch the same copy. */
/* "What entity is under this pixel?", asked by the engine for one frame (EngineRequestPick). The render thread
 * answers a few frames later (RendererGetPickResult): reading from the GPU right away would stall both. */
struct pick_request_t
{
	b32 b_enabled;
	s32 x; // pixels of the drawing area, origin top left
	s32 y;
};

struct frame_data_t
{
	u32 frame_number;
	b32 b_shown; // of a child window: it is drawn this frame (the main one always is)
	b32 b_scene; // the level is drawn in it; if not, only its UI, on black
	
	camera_t camera; // copy of the engine camera at the end of this frame's update
	
	lighting_t lighting; // the ambient light of the level, copied too

	b32 b_debug_grid; // draw the analytic grid overlay (toggled with G)

	debug_draw_list_t debug_draw; // shapes on top of the scene (gizmos), emptied at the start of every engine frame
	// The same, drawn with the scene's depth (tested, not written) after the meshes and sprites: what the game paints on the
	// world (the tiles of a board), behind whoever stands on it and what is in front. Not pickable. Emptied every frame too.
	debug_draw_list_t world_overlay;
	ui_draw_list_t ui_draw;       // 2D UI on top of everything (pixels), emptied at the start of every engine frame
	ui_draw_list_t game_ui_draw;  // the game's UI (EngineProcessGameUI): drawn before ui_draw, so under the editor's panels and
	                              // the engine's overlay. Emptied every frame too

	pick_request_t pick; // disabled at the start of every engine frame

	u32 view;               // enum_render_view
	u32 selected_entity_id; // outlined (editor selection); ENTITY_ID_NONE = nothing selected
	u32 isolated_entity_id; // only this entity is drawn and picked, on the grid (editor); ENTITY_ID_NONE = all
	b32 b_measure_gpu;      // the performance overlay is open: the GPU's time of the whole frame is wanted (RendererGPUFrameMs)
	b32 b_vsync;            // wait for the screen when presenting (frame.b_vsync of the configuration: it may change)
};

struct platform_event_t;

struct frame_pipeline_t
{
	frame_data_t buffers[2];                             // of the main window
	frame_data_t child_buffers[2][WINDOW_CHILDREN_MAX]; // of its children (window_manager.h), as if each one were the only one
	
	u32 game_index;
	u32 render_index;
	
	platform_event_t *engine_event;
	platform_event_t *render_event;
};

