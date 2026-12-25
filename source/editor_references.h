/* date = December 25th 2026 */

/* The tab of the references: an asset in the middle, on the left who uses it and on the right what it uses, each side a tree that opens
 * level by level (asset_references.h). There is only one, and it is of no asset: another one asked for takes its place in it.
 *
 * It can also show, instead of the tree, every asset of one class that is reached from it however deep: "all the textures of this level", or
 * "the levels this texture ends in".
 *
 * What is on disk is what counts. Each time the tab comes to the front, and with Refresh, it looks for the files that changed, a little each
 * frame; the one in the middle is read at once. */

#if WITH_EDITOR

#define EDITOR_REFERENCES_TAB        "References" // its name, in the place of a tab's asset
#define EDITOR_REFERENCES_BACK_MAX   32
#define EDITOR_REFERENCES_OPEN_MAX   256   // rows unfolded at once
#define EDITOR_REFERENCES_ROWS_MAX   2048  // of a side
#define EDITOR_REFERENCES_DEPTH_MAX  16
#define EDITOR_REFERENCES_ROW_HEIGHT 22.0f
#define EDITOR_REFERENCES_INDENT     18.0f
#define EDITOR_REFERENCES_MARGIN     8.0f
#define EDITOR_REFERENCES_READ_MS    2.0 // of a frame, for the files

struct editor_references_t
{
	ui_state_t ui;
	editor_notice_t notice;
	engine_shared_data_t *shared_data;
	asset_references_t asset_references;
	name_t center;                            // the asset in the middle
	name_t back[EDITOR_REFERENCES_BACK_MAX];  // the ones before it, the last at the end; full, the oldest goes
	u32 back_count;
	u32 show_type;                            // AssetType_None = the trees; a class = all of that class, however deep
	u64 open[EDITOR_REFERENCES_OPEN_MAX];     // the keys of the rows unfolded
	u32 open_count;
	u64 seen_frame;                           // the last one it was in front
	editor_open_asset_t open_asset;           // asked for this frame
};

/* A line of a side. */
struct editor_references_row_t
{
	name_t asset;
	u32 depth;     // 0 = it is right next to the one in the middle
	u64 key;       // of its place: the same asset in two branches unfolds apart
	u32 count;     // times it is in the file, 0 = not said (a class however deep)
	b32 b_by_name; // a level, by its name
	b32 b_more;    // it can be unfolded
	b32 b_open;
	b32 b_again;   // it is above in its own branch: it is not unfolded again
};

/** This asset in the middle; the one there was, to go back to. */
global_f void
EditorReferencesShow(editor_references_t *editor_references, name_t asset);

/** The one before in the middle. Nothing if there is none. */
global_f void
EditorReferencesBack(editor_references_t *editor_references);

/** Unfolds this row, or folds it. */
global_f void
EditorReferencesToggle(editor_references_t *editor_references, u64 key);

/** The lines of a side, from top to bottom, by class and then by path. In arena, 0 and none if there is no room (logged). */
global_f editor_references_row_t*
EditorReferencesRows(arena_t *arena, editor_references_t *editor_references, b32 b_used_by, u32 *out_count);

/** A frame of the tab. b_unsaved: some asset that is open has changes that its file does not have. */
global_f void
EditorReferencesUpdate(editor_references_t *editor_references, ui_input_t *input, ui_draw_list_t *draw, font_t *font, b32 b_unsaved);

#endif // WITH_EDITOR
