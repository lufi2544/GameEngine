/* date = December 21st 2026 */

/* The Data Asset Inspector: what a Data Asset is edited with. A Data Asset is a reflected struct in its own file, only data, like Unreal's
 * (a dialog, a card: asset_type_desc_t::b_data_asset); its logic is the code that uses it. Every one of them is edited here, with its
 * reflection: no editor code for each class, a new class of Data Asset has an editor already. The classes with a form of their own (an
 * actor type, a widget, an animation) have their own editors: what the Assets panel's Edit opens for each class is a table
 * (k_editor_asset_edits, editor.cpp).
 *
 * It is editor.exe in another process (--tool data_asset --type <its class, "Dialog">, optionally --asset <the .asset>), which reads what
 * the game declares without running its code (GameModuleReadTypes). The editor opens it: Tools > the class, or Edit in the Assets panel.
 *
 *   - top: which asset of that class; make a new one, save, undo;
 *   - left: its lists (each MY_PROPERTY(count=...) pointer of its struct), their elements: pick, add, duplicate, delete, up and down;
 *   - right: the asset's own fields and the picked element's (EditorDrawEditableProperties: a soft asset is a dropdown of every asset).
 *
 * What is edited lives in a block of its own: the struct, then a room of DATA_ASSET_INSPECTOR_LIST_SIZE for each list (its pointer points
 * there). Undo keeps whole copies of that block, so the pointers in a copy are right when it comes back. */

#if WITH_EDITOR

#define DATA_ASSET_INSPECTOR_UNDO_MAX    32
#define DATA_ASSET_INSPECTOR_STRUCT_MAX  Kilobyte(4)  // the asset's struct
#define DATA_ASSET_INSPECTOR_LIST_SIZE   Kilobyte(16) // the elements of one list
#define DATA_ASSET_INSPECTOR_LISTS_MAX   8            // the lists of one class (its MY_PROPERTY(count=...) members)
#define DATA_ASSET_INSPECTOR_BLOCK_MAX   (DATA_ASSET_INSPECTOR_STRUCT_MAX + DATA_ASSET_INSPECTOR_LISTS_MAX * DATA_ASSET_INSPECTOR_LIST_SIZE)
#define DATA_ASSET_INSPECTOR_MEMORY      ((u64)DATA_ASSET_INSPECTOR_BLOCK_MAX * (DATA_ASSET_INSPECTOR_UNDO_MAX + 2)) // history, working, loading
#define DATA_ASSET_INSPECTOR_NAME_MAX    48

// Places in the window, in pixels.
#define DATA_ASSET_INSPECTOR_MARGIN      8.0f
#define DATA_ASSET_INSPECTOR_TOP         72.0f // under the panel of the file
#define DATA_ASSET_INSPECTOR_LISTS_WIDTH 340.0f

/* A list of the class, from its reflection: a pointer with its count (MY_PROPERTY(count=...)). */
struct data_asset_inspector_list_t
{
	member_definition *member; // the pointer: its name, offset, element type and count_offset
	u32 element_size;
};

struct data_asset_inspector_t
{
	asset_registry_t *asset_registry;
	engine_shared_data_t *shared_data; // the subsystems it reads its files with
	string_table_t *string_table;
	asset_type_desc_t *asset_type_desc; // the class it edits; 0 = there is none of that name, or it cannot edit it (said on screen)
	data_asset_inspector_list_t lists[DATA_ASSET_INSPECTOR_LISTS_MAX];
	u32 list_count;
	char type_name[DATA_ASSET_INSPECTOR_NAME_MAX];
	u32 block_size;          // the struct's room and its lists': what is edited, and each copy of the history

	u8 *working;             // what is being edited
	u8 *loading;             // where a file is read before it is copied in
	name_t file;             // its asset, none = none open
	b32 b_unknown_keys;      // the file has things that saving would lose: it is not saved over
	u32 selected_list;       // the list of the element picked, list_count = none
	u32 selected_element;

	// history + block_size * ((history_first + n) % DATA_ASSET_INSPECTOR_UNDO_MAX): how it was after each change.
	u8 *history;
	u32 history_first;
	u32 history_count;
	u32 history_position;
	s32 history_saved;       // the one in the file, -1 = no longer in the list

	char new_name[DATA_ASSET_INSPECTOR_NAME_MAX];
	editor_notice_t notice;
};

/** memory: DATA_ASSET_INSPECTOR_MEMORY bytes. asset_type_desc: the class (0: the tool says there is none called type_name). Nothing open. */
global_f void
DataAssetInspectorInit(data_asset_inspector_t *tool, arena_t *memory, engine_shared_data_t *shared_data, asset_type_desc_t *asset_type_desc,
                       char *type_name);

/** Opens this asset. False, with a notice, if it is not of the class, cannot be read or a list does not fit in its room: the one there
 * was stays. What was not saved is lost: who asks looks at DataAssetInspectorIsDirty. */
global_f b32
DataAssetInspectorOpen(data_asset_inspector_t *tool, name_t file);

/** A new asset of the class, all zero, at relative_path under GameAssetDir() ("dialogs/bar_fight": its folder made if it is
 * not there; never over another), and opens it. False, with a notice, if not. */
global_f b32
DataAssetInspectorNew(data_asset_inspector_t *tool, char *relative_path);

/** Writes it. False, with a notice, if the file had unknown keys or could not be written. */
global_f b32
DataAssetInspectorSave(data_asset_inspector_t *tool);

global_f b32
DataAssetInspectorIsDirty(data_asset_inspector_t *tool);

global_f void
DataAssetInspectorUndo(data_asset_inspector_t *tool);

global_f void
DataAssetInspectorRedo(data_asset_inspector_t *tool);

/** How many elements the list has now. */
global_f u32
DataAssetInspectorCount(data_asset_inspector_t *tool, u32 list);

/** An element of the list (its struct), 0 if there is no such one. */
global_f void*
DataAssetInspectorElement(data_asset_inspector_t *tool, u32 list, u32 element);

/** A new element at the end of the list, zeroed; it is picked. False, with a notice, if the list's room is full. */
global_f b32
DataAssetInspectorAdd(data_asset_inspector_t *tool, u32 list);

/** A copy of the element right after it; it is picked. */
global_f b32
DataAssetInspectorDuplicate(data_asset_inspector_t *tool, u32 list, u32 element);

/** The element goes; the one after it is picked (or the one before, if it was the last). */
global_f void
DataAssetInspectorDelete(data_asset_inspector_t *tool, u32 list, u32 element);

/** Before the one above (b_up) or after the one below. False if there is none. */
global_f b32
DataAssetInspectorMove(data_asset_inspector_t *tool, u32 list, u32 element, b32 b_up);

/** A frame: builds the whole UI and does what it asks. */
global_f void
DataAssetInspectorUpdate(data_asset_inspector_t *tool, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font, font_t *mono_font,
                    f32 dt);

/** Nothing to lose, or it is the second time it is asked, with the warning on screen. */
global_f b32
DataAssetInspectorMayClose(data_asset_inspector_t *tool);

// As a tool: its row in k_editor_tools (editor_tool.h), what it takes of the editor sandbox and its functions.
enum enum_data_asset_inspector_sandbox
{
	DataAssetInspectorSandbox_Blocks, // DataAssetInspectorInit's memory

	DataAssetInspectorSandbox_Num
};

static const memory_sandbox_desc_t k_data_asset_inspector_sandboxes[] =
{
	{ DataAssetInspectorSandbox_Blocks, (u32)DATA_ASSET_INSPECTOR_MEMORY + Kilobyte(1) },
};
static_assert((ArrayCount(k_data_asset_inspector_sandboxes)) == DataAssetInspectorSandbox_Num, "One row per sandbox of the Data Asset Inspector");

global_f void
DataAssetInspectorStart(engine_t *engine, memory_manager_t *memory);

global_f void
DataAssetInspectorRun(editor_tool_frame_t *frame);

global_f b32
DataAssetInspectorCanClose();

#endif // WITH_EDITOR
