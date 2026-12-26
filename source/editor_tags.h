/* date = December 26th 2026 */

/* The tab of the gameplay tags (Tools > Tags; gameplay_tags.h): the project's data/game.tags as a tree, with how many files say each one. One
 * can be added, described, renamed and deleted. Every change is written to the file at once: there is nothing to save.
 *
 * Renaming and deleting change or look at other files, and the level and the tabs that show them: they are asked here (asked) and the
 * editor does them when the windows are built (EditorTabsApplyTagChange). Written by hand, the file is read by itself; Refresh, at once. */

#if WITH_EDITOR

#define EDITOR_TAGS_TAB             "Tags" // its name, in the place of a tab's asset
#define EDITOR_TAGS_ROW_HEIGHT      22.0f
#define EDITOR_TAGS_INDENT          20.0f
#define EDITOR_TAGS_MARGIN          8.0f
#define EDITOR_TAGS_SIDE_WIDTH      400.0f // of the panel of the one that is picked
#define EDITOR_TAGS_FILES_PER_FRAME 16     // looked at for who says each tag

enum enum_editor_tags_asked
{
	EditorTagsAsked_None,
	EditorTagsAsked_Rename, // the picked one, to asked_text
	EditorTagsAsked_Delete, // the picked one
};

struct editor_tags_t
{
	ui_state_t ui;
	editor_notice_t notice;
	engine_shared_data_t *shared_data;
	char search[GAMEPLAY_TAG_LENGTH_MAX];
	name_t selected;                 // none = none
	u32 asked;                       // enum_editor_tags_asked
	char asked_text[GAMEPLAY_TAG_LENGTH_MAX];
	u32 uses[GAMEPLAY_TAGS_MAX];     // files that say each one of the list, or one under it
	u32 next_file;                   // of the registry, the next one to look at
	u64 counted_write_time;          // of the list the uses are of
	u32 counted_count;
	u64 seen_frame;                  // the last one it was in front
};

/** Looks again for who says each tag, a few files each frame. */
global_f void
EditorTagsCountAgain(editor_tags_t *editor_tags);

/** A new tag, in the list and its file, and picked. False if it cannot be (said in the notice). */
global_f b32
EditorTagsNew(editor_tags_t *editor_tags, char *text);

/** A frame of the tab. */
global_f void
EditorTagsUpdate(editor_tags_t *editor_tags, ui_input_t *input, ui_draw_list_t *draw, font_t *font);

#endif // WITH_EDITOR
