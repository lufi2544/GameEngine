/* date = December 21st 2026 */

/* The game asset tool: an asset of one of the game's classes (asset_types.h, a dialog...) edited with its reflection. The editor draws it
 * from what the game declares; no code of the game runs (GameModuleReadTypes: only its types). It is editor.exe in another process
 * (--tool asset --type <its class, "Dialog">, optionally --asset <the .asset>). The editor opens it: Tools > the class, or Edit in the
 * Assets panel.
 *
 *   - top: which asset of that class; make a new one, save, undo;
 *   - left: its lists (each MY_PROPERTY(count=...) pointer of its struct), their elements: pick, add, duplicate, delete, up and down;
 *   - right: the asset's own fields and the picked element's (EditorDrawEditableProperties: a soft asset is a dropdown of every asset).
 *
 * What is edited lives in a block of its own: the struct, then a room of GAME_ASSET_TOOL_LIST_SIZE for each list (its pointer points
 * there). Undo keeps whole copies of that block, so the pointers in a copy are right when it comes back. */

#if WITH_EDITOR

#define GAME_ASSET_TOOL_UNDO_MAX    32
#define GAME_ASSET_TOOL_STRUCT_MAX  Kilobyte(4)  // the asset's struct
#define GAME_ASSET_TOOL_LIST_SIZE   Kilobyte(16) // the elements of one list
#define GAME_ASSET_TOOL_LISTS_MAX   8            // the lists of one class (its MY_PROPERTY(count=...) members)
#define GAME_ASSET_TOOL_BLOCK_MAX   (GAME_ASSET_TOOL_STRUCT_MAX + GAME_ASSET_TOOL_LISTS_MAX * GAME_ASSET_TOOL_LIST_SIZE)
#define GAME_ASSET_TOOL_MEMORY      ((u64)GAME_ASSET_TOOL_BLOCK_MAX * (GAME_ASSET_TOOL_UNDO_MAX + 2)) // history, working, loading
#define GAME_ASSET_TOOL_NAME_MAX    48

// Places in the window, in pixels.
#define GAME_ASSET_TOOL_MARGIN      8.0f
#define GAME_ASSET_TOOL_TOP         72.0f // under the panel of the file
#define GAME_ASSET_TOOL_LISTS_WIDTH 340.0f

/* A list of the class, from its reflection: a pointer with its count (MY_PROPERTY(count=...)). */
struct game_asset_tool_list_t
{
	member_definition *member; // the pointer: its name, offset, element type and count_offset
	u32 element_size;
};

struct game_asset_tool_t
{
	asset_registry_t *asset_registry;
	engine_shared_data_t *shared_data; // the subsystems it reads its files with
	string_table_t *string_table;
	arena_t *scratch;          // the temporary memory (g_memory.transient)
	asset_type_desc_t *asset_type_desc; // the class it edits; 0 = the game has none of that name (said on screen)
	game_asset_tool_list_t lists[GAME_ASSET_TOOL_LISTS_MAX];
	u32 list_count;
	char type_name[GAME_ASSET_TOOL_NAME_MAX];
	u32 block_size;          // the struct's room and its lists': what is edited, and each copy of the history

	u8 *working;             // what is being edited
	u8 *loading;             // where a file is read before it is copied in
	name_t file;             // its asset, none = none open
	b32 b_unknown_keys;      // the file has things that saving would lose: it is not saved over
	u32 selected_list;       // the list of the element picked, list_count = none
	u32 selected_element;

	// history + block_size * ((history_first + n) % GAME_ASSET_TOOL_UNDO_MAX): how it was after each change.
	u8 *history;
	u32 history_first;
	u32 history_count;
	u32 history_position;
	s32 history_saved;       // the one in the file, -1 = no longer in the list

	char new_name[GAME_ASSET_TOOL_NAME_MAX];
	editor_notice_t notice;
};

/** memory: GAME_ASSET_TOOL_MEMORY bytes. type: the class (0: the tool says the game has none called type_name). Nothing open. */
global_f void
GameAssetToolInit(game_asset_tool_t *tool, arena_t *memory, asset_registry_t *asset_registry, engine_shared_data_t *shared_data,
                  asset_type_desc_t *asset_type_desc, char *type_name);

/** Opens this asset. False, with a notice, if it is not of the class, cannot be read or a list does not fit in its room: the one there
 * was stays. What was not saved is lost: who asks looks at GameAssetToolIsDirty. */
global_f b32
GameAssetToolOpen(game_asset_tool_t *tool, name_t file);

/** A new asset of the class, with its default values, at relative_path under GameAssetDir() ("dialogs/bar_fight": its folder made if it is
 * not there; never over another), and opens it. False, with a notice, if not. */
global_f b32
GameAssetToolNew(game_asset_tool_t *tool, char *relative_path);

/** Writes it. False, with a notice, if the file had unknown keys or could not be written. */
global_f b32
GameAssetToolSave(game_asset_tool_t *tool);

global_f b32
GameAssetToolIsDirty(game_asset_tool_t *tool);

global_f void
GameAssetToolUndo(game_asset_tool_t *tool);

global_f void
GameAssetToolRedo(game_asset_tool_t *tool);

/** How many elements the list has now. */
global_f u32
GameAssetToolCount(game_asset_tool_t *tool, u32 list);

/** An element of the list (its struct), 0 if there is no such one. */
global_f void*
GameAssetToolElement(game_asset_tool_t *tool, u32 list, u32 element);

/** A new element at the end of the list, zeroed; it is picked. False, with a notice, if the list's room is full. */
global_f b32
GameAssetToolAdd(game_asset_tool_t *tool, u32 list);

/** A copy of the element right after it; it is picked. */
global_f b32
GameAssetToolDuplicate(game_asset_tool_t *tool, u32 list, u32 element);

/** The element goes; the one after it is picked (or the one before, if it was the last). */
global_f void
GameAssetToolDelete(game_asset_tool_t *tool, u32 list, u32 element);

/** Before the one above (b_up) or after the one below. False if there is none. */
global_f b32
GameAssetToolMove(game_asset_tool_t *tool, u32 list, u32 element, b32 b_up);

/** A frame: builds the whole UI and does what it asks. */
global_f void
GameAssetToolUpdate(game_asset_tool_t *tool, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font, font_t *mono_font,
                    f32 dt);

/** Nothing to lose, or it is the second time it is asked, with the warning on screen. */
global_f b32
GameAssetToolMayClose(game_asset_tool_t *tool);

// As a tool: its row in k_editor_tools (editor_tool.h), what it takes of the editor sandbox and its functions.
enum enum_game_asset_tool_sandbox
{
	GameAssetToolSandbox_Blocks, // GameAssetToolInit's memory

	GameAssetToolSandbox_Num
};

static const memory_sandbox_desc_t k_game_asset_tool_sandboxes[] =
{
	{ GameAssetToolSandbox_Blocks, (u32)GAME_ASSET_TOOL_MEMORY + Kilobyte(1) },
};
static_assert((ArrayCount(k_game_asset_tool_sandboxes)) == GameAssetToolSandbox_Num, "One row per sandbox of the game asset tool");

global_f void
GameAssetToolStart(engine_t *engine, memory_manager_t *memory);

global_f void
GameAssetToolRun(editor_tool_frame_t *frame);

global_f b32
GameAssetToolCanClose();

#endif // WITH_EDITOR
