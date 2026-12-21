/* date = December 21st 2026 */

/* A dialog: who speaks and what each says, in order (asset Dialog, data/dialogs/). Made with the game asset tool; the dialog player
 * (dialog_player.h) shows it, letter by letter, in the widget it names. */

/* One who speaks in it: the name its lines say, and the colour of that name on screen. */
MY_STRUCT()
struct dialog_speaker_t
{
	MY_PROPERTY()
	name_t name;

	MY_PROPERTY()
	color_t color;
};

/* One line: who says it (a speaker's name) and what. */
MY_STRUCT()
struct dialog_line_t
{
	MY_PROPERTY()
	name_t speaker;

	MY_PROPERTY()
	name_t text;
};

MY_STRUCT()
struct dialog_asset_t
{
	MY_PROPERTY()
	soft_asset_t widget; // the widget it is shown in (its elements called speaker, text and next: DialogWidgetId)

	MY_PROPERTY()
	buffer_t speakers;   // dialog_speaker_t

	MY_PROPERTY()
	buffer_t lines;      // dialog_line_t
};

inline u32
DialogLineCount(dialog_asset_t *dialog)
{
	return (u32)(dialog->lines.size / sizeof(dialog_line_t));
}

/** Its line idx, 0 if there is none. */
inline dialog_line_t*
DialogLine(dialog_asset_t *dialog, u32 idx)
{
	return (idx < DialogLineCount(dialog)) ? (dialog_line_t*)dialog->lines.data + idx : 0;
}

/** The speaker of this name, 0 if it has none (a line that names nobody it lists). */
inline dialog_speaker_t*
DialogFindSpeaker(dialog_asset_t *dialog, name_t name)
{
	u32 count = (u32)(dialog->speakers.size / sizeof(dialog_speaker_t));
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		dialog_speaker_t *speaker = (dialog_speaker_t*)dialog->speakers.data + idx;
		if(NameEquals(speaker->name, name))
		{
			return speaker;
		}
	}
	return 0;
}
