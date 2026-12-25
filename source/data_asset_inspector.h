/* date = December 21st 2026 */

/* The Data Asset Inspector: what a Data Asset is edited with. A Data Asset is a reflected struct in its own file, only data, like Unreal's
 * (a dialog, a card: AssetTypeIsDataAsset); its logic is the code that uses it. Every one of them is edited here, with its
 * reflection: no editor code for each class, a new class of Data Asset has an editor already. The classes with a form of their own (an
 * actor type, a widget, an animation) have their own editors: which one each class opens is a table (k_editor_tab_of_assets, editor_tab.cpp).
 *
 * It is what they open with, in a tab of the editor (editor_tab.h).
 *
 *   - top: which asset; save, undo;
 *   - left: its lists (each array of its struct), their elements: pick, add, duplicate, delete, up and down;
 *   - right: the asset's own fields and the picked element's (EditorDrawEditableProperties: a soft asset is a dropdown of every asset; a text is as
 *     wide as the panel, in the lines it needs; a name that one of its arrays has is picked from it: EditorFindNames).
 *
 * What is edited is the struct itself, its arrays inside it (the used elements: up to the last one that is not zero). Undo keeps whole
 * copies of it. */

#if WITH_EDITOR

#define DATA_ASSET_INSPECTOR_UNDO_MAX    32
#define DATA_ASSET_INSPECTOR_STRUCT_MAX  Kilobyte(8)  // the asset's struct, its arrays inside it
#define DATA_ASSET_INSPECTOR_LISTS_MAX   8            // the arrays of one class
#define DATA_ASSET_INSPECTOR_MEMORY      ((u64)DATA_ASSET_INSPECTOR_STRUCT_MAX * (DATA_ASSET_INSPECTOR_UNDO_MAX + 2)) // history, working, loading
#define DATA_ASSET_INSPECTOR_NAME_MAX    48
#define DATA_ASSET_INSPECTOR_LABEL_MAX   (UI_EDIT_MAX * 2) // an element in its list: its texts, whole
#define DATA_ASSET_INSPECTOR_TEXT_WIDTH  700.0f // the widest a text is: longer lines are hard to read

// Places in the window, in pixels.
#define DATA_ASSET_INSPECTOR_MARGIN      8.0f
#define DATA_ASSET_INSPECTOR_TOP         72.0f // under the panel of the file
#define DATA_ASSET_INSPECTOR_LISTS_WIDTH 440.0f // what each line of a dialog says is read here

/* A list of the class, from its reflection: one of its arrays (MemberFlag_IsArray); its used elements are up to the last one that is not
 * zero. */
struct data_asset_inspector_list_t
{
	member_definition *member; // the array: its name, offset, element type and array_count
	u32 element_size;
};

/* What is wrong in an asset of a class (DataAssetFindProblem). */
struct data_asset_problem_t
{
	member_definition *list; // the array it is in, 0 = in its own fields (or it is the whole list that is empty)
	u32 element;
	char text[SERIALIZER_ERROR_MAX]; // "lines 2 needs its text"; "" = nothing
};

/** The first thing that is wrong, by what the reflection of its struct says: something Required that is zero, a list that is Required with
 * nothing in it, or a name that is of one of its lists (a line's speaker, of speakers) and is not there. False if nothing is. */
global_f b32
DataAssetFindProblem(u32 meta_type, void *data, data_asset_problem_t *problem);

struct data_asset_inspector_t
{
	asset_registry_t *asset_registry;
	engine_shared_data_t *shared_data; // the subsystems it reads its files with
	string_table_t *string_table;
	asset_type_desc_t *asset_type_desc; // the class it edits; 0 = it cannot edit it (logged)
	data_asset_inspector_list_t lists[DATA_ASSET_INSPECTOR_LISTS_MAX];
	u32 list_count;
	u32 block_size;          // the struct's size: what is edited, and each copy of the history

	u8 *working;             // what is being edited
	u8 *loading;             // where a file is read before it is copied in
	name_t file;             // its asset, none = none open
	name_t text_source;      // the text it was made from (editor_text_import.h), while it is there: it is changed in it, here it is only seen
	u64 write_time;          // of its file then: read again when it is imported again
	f32 write_time_wait;     // seconds until it is looked at again
	b32 b_unknown_keys;      // the file has things that saving would lose: it is not saved over
	u32 selected_list;       // the list of the element picked, list_count = none
	u32 selected_element;

	editor_copies_t history; // how it was after each change (DATA_ASSET_INSPECTOR_UNDO_MAX)

	data_asset_problem_t problem; // of what is being edited, looked for every frame

	editor_notice_t notice;
	editor_open_asset_t open_asset; // asked for this frame: the tab opens it
};

/** memory: DATA_ASSET_INSPECTOR_MEMORY bytes. asset_type_desc: the class; the tool has it at 0 if it cannot edit it. Nothing open. */
global_f void
DataAssetInspectorInit(data_asset_inspector_t *tool, arena_t *memory, engine_shared_data_t *shared_data, asset_type_desc_t *asset_type_desc);

/** Opens this asset. False, with a notice, if it is not of the class or cannot be read: the one there was stays. What was not saved is lost: who asks looks at DataAssetInspectorIsDirty. */
global_f b32
DataAssetInspectorOpen(data_asset_inspector_t *tool, name_t file);

/** Writes it. False, with a notice, if the file had unknown keys or could not be written. */
global_f b32
DataAssetInspectorSave(data_asset_inspector_t *tool);

global_f b32
DataAssetInspectorIsDirty(data_asset_inspector_t *tool);

global_f void
DataAssetInspectorUndo(data_asset_inspector_t *tool);

global_f void
DataAssetInspectorRedo(data_asset_inspector_t *tool);

/** How many elements the list uses now: up to the last one that is not zero. */
global_f u32
DataAssetInspectorCount(data_asset_inspector_t *tool, u32 list);

/** An element of the list (its struct), used or not; 0 past the array's size. */
global_f void*
DataAssetInspectorElement(data_asset_inspector_t *tool, u32 list, u32 element);

/** The first empty element of the list, picked (it counts once something is set in it). False, with a notice, if the array is full. */
global_f b32
DataAssetInspectorAdd(data_asset_inspector_t *tool, u32 list);

/** A copy of the element right after it (the ones after move down); it is picked. False if the array is full. */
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
DataAssetInspectorUpdate(data_asset_inspector_t *tool, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font,
                    f32 dt);

#endif // WITH_EDITOR
