/* date = December 23rd 2026 */

/* The asset browser: the project's assets by folders, to find one (search, filters by class) and open it with a double click. It is the
 * drawer at the bottom of the editor (Ctrl+B); the Log (F1) opens in the same place. Included by editor.h.
 *
 * It reads no disk: folders and assets come out of the asset registry, every frame (some hundreds of rows). What can be seen is
 * decided by functions without UI (EditorBrowserFolders, EditorBrowserFind), and only the cards on screen are built. */

#define EDITOR_BROWSER_SEARCH_MAX       64
#define EDITOR_BROWSER_NAME_MAX         64
#define EDITOR_BROWSER_CLOSED_MAX       64     // folders of the tree that are folded
#define EDITOR_BROWSER_THUMBNAILS_MAX   64     // pictures kept loaded: more than the cards that fit on a big screen are unloaded first
#define EDITOR_BROWSER_HEIGHT           280.0f // when the editor starts; its top edge is dragged
#define EDITOR_BROWSER_HEIGHT_MIN       150.0f
#define EDITOR_BROWSER_HEIGHT_MAX_SHARE 0.7f   // of the window
#define EDITOR_BROWSER_TREE_WIDTH       180.0f
#define EDITOR_BROWSER_SEARCH_WIDTH     170.0f
#define EDITOR_BROWSER_BLUEPRINTS_MAX   64      // whose they are, the last ones seen
#define EDITOR_BROWSER_CARD_WIDTH       112.0f
#define EDITOR_BROWSER_CARD_HEIGHT      116.0f
#define EDITOR_BROWSER_FOLDER_HEIGHT    26.0f  // a folder among the cards: only its name
#define EDITOR_BROWSER_PICTURE_HEIGHT   72.0f  // of the card
#define EDITOR_BROWSER_GAP              8.0f   // between cards
#define EDITOR_BROWSER_ROW_HEIGHT       22.0f  // as a list
#define EDITOR_BROWSER_MENU_WIDTH       190.0f
#define EDITOR_BROWSER_RENAME_WIDTH    320.0f
#define EDITOR_BROWSER_DELETE_WIDTH    420.0f
#define EDITOR_BROWSER_USERS_MAX       5
#define EDITOR_BROWSER_TYPES_MAX        (AssetType_Num + GAME_TYPES_MAX)

/* The picture of a texture's card, held (AssetManagerTexture) while it is here. */
struct editor_browser_thumbnail_t
{
	name_t path;    // of the asset, none = free
	u32 texture;    // its handle, 0 = it could not be loaded
	f32 width;      // of the picture, pixels
	f32 height;
	u64 seen_frame; // the last UI frame its card was on screen
};

/* Whose a blueprint is, by the events in its file: read when its card is seen, and again if the file changes. */
struct editor_browser_blueprint_t
{
	name_t path;    // none = free
	u64 write_time; // of its file when it was read
	u32 asset_type; // the Data Asset it is of (a quest), AssetType_None = an actor's
	u64 seen_frame; // the last UI frame it was on screen
};

struct editor_browser_t
{
	b32 b_open;
	f32 height;
	name_t folder;                             // the one open ("../data/textures"), none = the first
	char search[EDITOR_BROWSER_SEARCH_MAX];
	b32 b_types[EDITOR_BROWSER_TYPES_MAX];     // the classes asked for (EditorBrowserTypeSlot); none = all of them
	b32 b_list;                                // rows, not cards
	name_t closed_folders[EDITOR_BROWSER_CLOSED_MAX];
	name_t menu_path;                          // what the menu of the right click is of
	ui_rect_t selected_rect;                   // where the one selected is seen this frame, empty = it is not
	b32 b_rename_asked;                        // Ctrl+R or the menu: the one selected gets its box to be renamed
	name_t rename_path;                        // the one that has it
	u32 rename_users;                          // the files that name it
	char rename_name[PLATFORM_MAX_PATH];       // the name written in it
	b32 b_delete_asked;                        // the menu: the one selected gets its box to be deleted
	name_t delete_path;                        // the one that has it
	name_t delete_users[EDITOR_BROWSER_USERS_MAX]; // the first files that name it: then it is not deleted
	u32 delete_user_count;                     // all of them
	name_t delete_made_from;                   // what an import would make it from again, none = nothing
	name_t deleted_path;                       // the last one deleted, none = none: it can be put back
	name_t deleted_trash;                      // ... and where it is
	char new_name[EDITOR_BROWSER_NAME_MAX];
	editor_browser_thumbnail_t thumbnails[EDITOR_BROWSER_THUMBNAILS_MAX];
	editor_browser_blueprint_t blueprints[EDITOR_BROWSER_BLUEPRINTS_MAX];
};

/* One thing in the browser: an asset or a folder. */
struct editor_browser_item_t
{
	name_t path;
	asset_t *asset; // 0 = a folder
};

/** How a class of asset looks: its colour (the same in its cards, its filter and its tab) and its name, one of them ("Mesh"). */
global_f ui_color_t
EditorAssetTypeColor(u32 asset_type);

global_f char*
EditorAssetTypeName(u32 asset_type);

/** The folders that have assets, and the ones they are in, each one before what is inside it. In arena. */
global_f name_t*
EditorBrowserFolders(arena_t *arena, asset_registry_t *asset_registry, string_table_t *string_table, u32 *count);

/** The button of a class: only that one is asked for, or all of them if it was the only one. b_add (Ctrl): it goes with the ones there are, or
 * out of them. */
global_f void
EditorBrowserPickType(editor_browser_t *browser, u32 asset_type, b32 b_add);

/** True if a class is asked for or something is searched: then what is in the folders inside the open one is shown too. */
global_f b32
EditorBrowserIsFiltering(editor_browser_t *browser);

/** What the browser shows: the folders inside the open one and its assets; searching or filtering, the assets in it or deeper that
 * have every word of the search in their name (without case) and are of the classes asked for. In arena. */
global_f editor_browser_item_t*
EditorBrowserFind(arena_t *arena, editor_browser_t *browser, asset_registry_t *asset_registry, name_t *folders, u32 folder_count,
                  u32 *count);

/** Nothing searched, no class asked for. */
global_f void
EditorBrowserClearFilters(editor_browser_t *browser);

/** If name has every word of search in it, without case and in any order. */
global_f b32
EditorBrowserMatches(char *name, char *search);

/** If the editor makes assets of this class: not the ones that come from a file of another program (a texture). */
global_f b32
EditorBrowserCanMakeAsset(u32 asset_type);

/** A new asset of this class in this folder, with what it needs to be valid; never over another. Its path, NAME_NONE with reason. */
global_f name_t
EditorBrowserNewAsset(engine_shared_data_t *shared_data, char *folder, char *name, u32 asset_type, char **reason, char *blueprint_event = 0);
