/* date = December 18th 2026 */

/* editor.exe as a tool (--tool <name>): a window with only that tool's UI. It is a run of its own, next to EngineRun: main
 * picks one of the two, once, and neither knows about the other. From the engine it uses the window, the renderer, the
 * input and the frames; there is no level, no game and no editor_t. The assets, only if the tool asks for them.
 *
 * A new tool = its enum + a row in k_editor_tools (editor_tool.cpp) with its functions and its table of sandboxes. The window, the frames and
 * the UI are the same for all, and the Tools list of the editor comes out of the table. */

#if WITH_EDITOR

enum enum_editor_tool
{
	EditorTool_None,
	EditorTool_Telemetry,
	EditorTool_Animation,
	EditorTool_Widget,
	EditorTool_DataAsset, // the Data Asset Inspector: a class of Data Asset (--type), one entry per class in the Tools list

	EditorTool_Num
};

/* What a tool has in a frame to build its UI. */
struct editor_tool_frame_t
{
	ui_state_t *ui;
	ui_input_t *input;
	ui_draw_list_t *draw;
	font_t *font;
	font_t *mono_font;
	f32 dt; // seconds the last frame lasted
};

/** Once, before the first frame. engine: the subsystems a tool has (b_tools), never from a global. memory: the editor
 * sandbox divided with the tool's table (its sandboxes in the row). */
typedef void editor_tool_init_t(engine_t *engine, memory_manager_t *memory);

/** A frame of the tool: builds its UI and does what it asks. */
typedef void editor_tool_update_t(editor_tool_frame_t *frame);

/** Esc or the X of the window: true if it can close now. False: it has something to say first (not saved). */
typedef b32 editor_tool_can_close_t();

struct editor_tool_desc_t
{
	u32 tool;     // enum_editor_tool
	char *name;   // of --tool, and of its log
	char *title;  // of its window, and in the Tools list
	editor_tool_init_t *init;
	editor_tool_update_t *update;
	editor_tool_can_close_t *can_close; // 0 = always
	memory_sandbox_desc_t *sandboxes;   // what it takes of the editor sandbox (it runs in a process of its own: all it is)
	u32 sandbox_count;
};

/** The row of a tool (not None). */
global_f editor_tool_desc_t*
EditorToolDesc(u32 tool);

/** Runs the tool of --tool until its window closes (or Esc). Returns the exit code. */
global_f u32
EditorAsToolRun(engine_t *engine);

#endif // WITH_EDITOR
