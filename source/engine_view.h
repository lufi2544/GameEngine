/* date = December 19th 2026 */

/* What the engine shows: copied into every frame_data_t for the render thread. Engine thread only. */

struct engine_view_t
{
	b32 b_debug_grid;       // G
	camera_t *camera;       // what the main window is seen from, 0 = the engine's; written by the editor (a tab with its own world)
	u32 render_view;        // enum_render_view (F2, --view)
	u32 selected_entity_id; // outlined on screen; written by the editor
	u32 isolated_entity_id; // only this entity is drawn and picked (the editor's isolated view), with the grid;
	                        // ENTITY_ID_NONE = everything. Written by the editor
};
