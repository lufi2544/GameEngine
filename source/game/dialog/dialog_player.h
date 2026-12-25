/* date = December 21st 2026 */

/* The dialog player: the dialog that is being said, shared by every mode (it lives in game_state_t). Anyone starts one
 * (DialogStart); its widget shows who speaks and the line, letter by letter; the advance action ends the line, and then goes to the next
 * one; after the last, it is over. While one is said, the modes do not move the player (DialogIsActive), and the presses it takes are not
 * theirs. */

#define DIALOG_LETTERS_PER_SECOND 40.0f
#define DIALOG_WIDGET_DEFAULT     "../data/widgets/dialog_widget.asset" // neither the dialog nor the configuration says one

/* The elements of a dialog's widget the game names: any widget with these names can show a dialog. */
enum enum_dialog_widget_id
{
	DialogWidgetId_Speaker, // a label: who speaks, of their colour
	DialogWidgetId_Text,    // a label: the line, as far as it has been said
	DialogWidgetId_Next,    // shown when the line is whole: one more press goes on

	DialogWidgetId_Num
};

struct dialog_player_t
{
	soft_asset_t dialog;    // the one being said, none = none
	u32 line;               // its line on screen
	f32 letters;            // of it, said (they come with time)
	widget_handle_t widget; // where it is shown
};

/** Says this dialog from its first line, in its widget (one being said stops first). False (logged) if it is not a dialog, has no
 * lines, or its widget cannot be made: then nothing is said. */
internal_f b32
DialogStart(engine_shared_data_t *shared_data, dialog_player_t *dialog_player, soft_asset_t dialog);

/** A dialog is being said. */
internal_f b32
DialogIsActive(dialog_player_t *dialog_player);

/** Its frame: letters come with time; b_advance (the advance action, this frame) ends the line, or goes to the next one, or after the
 * last ends the dialog. Its widget shows it. */
internal_f void
DialogUpdate(engine_shared_data_t *shared_data, dialog_player_t *dialog_player, b32 b_advance, f32 dt);

/** Stops it now, its widget gone (a level that changes, a mode that wants it). */
internal_f void
DialogStop(engine_shared_data_t *shared_data, dialog_player_t *dialog_player);
