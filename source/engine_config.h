/* date = December 20th 2026 */

/* The engine's configuration (config.h, category Engine): what can change without building again, read from data/engine.config
 * when the engine starts. A section per struct; each field says in k_engine_config_fields (config.cpp) its range and whether it is
 * used at once (Live) or from the next start (Restart). Its default values: ConfigEngineDefaults. */

MY_STRUCT()
struct engine_config_frame_t
{
	MY_PROPERTY()
	u32 target_fps; // frames a second at most (the engine waits for the rest)

	MY_PROPERTY()
	bool b_vsync; // wait for the screen
};

MY_STRUCT()
struct engine_config_window_t
{
	MY_PROPERTY()
	u32 width; // of the drawing area, pixels; 0 = the usual window

	MY_PROPERTY()
	u32 height;
};

MY_STRUCT()
struct engine_config_render_t
{
	MY_PROPERTY()
	u32 msaa_samples; // 1 (none), 2 or 4

	MY_PROPERTY()
	u32 shadow_map_size; // pixels of each side of a face of a light's shadows

	MY_PROPERTY()
	u32 bloom_levels; // how far the glow goes (each one half the size of the one before)

	MY_PROPERTY()
	f32 bloom_strength;
};

MY_STRUCT()
struct engine_config_camera_t
{
	MY_PROPERTY()
	f32 view_height_default; // the zoom a new level starts with: world units from the bottom to the top of the screen

	MY_PROPERTY()
	f32 view_height_min;

	MY_PROPERTY()
	f32 view_height_max;

	MY_PROPERTY()
	f32 pan_speed; // screen heights per second

	MY_PROPERTY()
	f32 zoom_speed; // relative change per second

	MY_PROPERTY()
	f32 wheel_zoom; // relative change per notch

	MY_PROPERTY()
	f32 follow_speed; // of what is left to the edge of the dead zone, per second

	MY_PROPERTY()
	f32 follow_deadzone; // of the view height
};

/* How many of each there may be: memory taken when the engine starts. */
MY_STRUCT()
struct engine_config_limits_t
{
	MY_PROPERTY()
	u32 max_actors;

	MY_PROPERTY()
	u32 max_widgets;

	MY_PROPERTY()
	u32 max_widget_assets;

	MY_PROPERTY()
	u32 max_render_commands; // a frame
};

/* The memory of each sandbox (memory_manager.h), MB: taken when the engine starts. The small ones are not here. */
MY_STRUCT()
struct engine_config_memory_t
{
	MY_PROPERTY()
	u32 renderer;

	MY_PROPERTY()
	u32 geometry;

	MY_PROPERTY()
	u32 string_table;

	MY_PROPERTY()
	u32 actor_manager;

	MY_PROPERTY()
	u32 asset_registry;

	MY_PROPERTY()
	u32 editor;

	MY_PROPERTY()
	u32 ui;

	MY_PROPERTY()
	u32 game; // game.dll's memory, its temporary part too

	MY_PROPERTY()
	u32 game_transient; // of it, the temporary part (game_memory_t::transient)

	MY_PROPERTY()
	u32 trace;

	MY_PROPERTY()
	u32 addon_shapes;
};

MY_STRUCT()
struct engine_config_game_t
{
	MY_PROPERTY()
	name_t start_level; // relative to the levels folder

	MY_PROPERTY()
	name_t game_mode; // the path of the GameMode asset a level that says none is played with (game_mode.h)

	MY_PROPERTY()
	name_t dir; // the game's folder, from the project's saved/ (GameDir, paths.h): its assets are in it (GameAssetDir)
};

MY_STRUCT()
struct engine_config_player_t
{
	MY_PROPERTY()
	name_t controller; // the path of the actor asset of the player controller (player_controller.h), with its blueprint; none = an empty actor
};

MY_STRUCT()
struct engine_config_editor_t
{
	MY_PROPERTY()
	f32 snap; // world units, with Ctrl while dragging

	MY_PROPERTY()
	f32 rotation_snap; // degrees

	MY_PROPERTY()
	f32 scale_snap;

	MY_PROPERTY()
	u32 undo_max; // commands kept for undo
};

MY_STRUCT()
struct engine_config_t
{
	MY_PROPERTY()
	engine_config_frame_t frame;

	MY_PROPERTY()
	engine_config_window_t window;

	MY_PROPERTY()
	engine_config_render_t render;

	MY_PROPERTY()
	engine_config_camera_t camera;

	MY_PROPERTY()
	engine_config_limits_t limits;

	MY_PROPERTY()
	engine_config_memory_t memory;

	MY_PROPERTY()
	engine_config_game_t game;

	MY_PROPERTY()
	engine_config_player_t player;

	MY_PROPERTY()
	engine_config_editor_t editor;
};
