/* date = December 25th 2026 */

/* Dialogs from a text that a person writes (game/examples/dialogs.txt is the example, with everything it can have):
 *
 *     # a note
 *     Kira = #FF73BF           who speaks, and the colour of the name: before the first dialog
 *     == bar_rook              a dialog begins: the name of its asset
 *     Rook: You again.         who says it, and what
 *           Go home.           it begins with spaces: it goes on with the line before
 *
 * It only reads: a text comes in, structs come out. It knows of no file. All or nothing: with one line wrong there are no dialogs, and it says
 * which line and why, for who wrote it.
 *
 * Who asks is the editor (GameImportText, game_api.h): MY_STRUCT(DataAsset=Dialog, Import=(txt, dialogs)) declares DialogImportText, which
 * hands over what DialogImportRead understood. */

#define DIALOG_IMPORT_NAME_MAX  64  // of a dialog, and of who speaks, with its 0
#define DIALOG_IMPORT_CAST_MAX  32  // the names at the top of a file: in each dialog, DIALOG_SPEAKERS_MAX of them
#define DIALOG_IMPORT_ERROR_MAX TEXT_IMPORT_MESSAGE_MAX

/* One dialog of the text. */
struct dialog_imported_t
{
	name_t name;           // what goes after ==: its file, without folder or extension
	u32 line;              // of the text, from 1: where it begins
	dialog_asset_t dialog; // without widget: the one of data/game.config (dialog.widget)
};

struct dialog_import_t
{
	dialog_imported_t *dialogs; // in the arena
	u32 count;

	u32 error_line; // from 1; 0 = of the whole text
	char error[DIALOG_IMPORT_ERROR_MAX]; // "" = nothing is wrong

	u32 not_drawn_line; // the first one with a letter that the fonts do not have yet (accents): it is kept, but it is not seen. 0 = none
};

/** Reads the whole text. What it gives is in the arena, and its names in the string table. False if something is wrong (import->error). */
internal_f b32
DialogImportRead(arena_t *arena, string_table_t *string_table, char *text, u32 size, dialog_import_t *import);
