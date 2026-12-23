/* date = December 21st 2026 */

/* A dialog: who speaks and what each says, in order (asset Dialog, data/dialogs/). Made with the Data Asset Inspector; the dialog player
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

MY_STRUCT(DataAsset=Dialog)
struct dialog_asset_t
{
	MY_PROPERTY()
	soft_asset_t widget; // the widget it is shown in (its elements called speaker, text and next: DialogWidgetId)

	MY_PROPERTY(ConfigSize)
	dialog_speaker_t speakers[DIALOG_SPEAKERS_MAX]; // data/game_sizes.config; an empty one (no name) is none

	MY_PROPERTY(ConfigSize)
	dialog_line_t lines[DIALOG_LINES_MAX];          // the same; the lines are up to the last one with text
};

/** How many lines it says: up to the last one with text (the ones after it are empty, ZII). */
inline u32
DialogLineCount(dialog_asset_t *dialog)
{
	u32 count = ArrayCount(dialog->lines);
	while((count > 0) && NameIsNone(dialog->lines[count - 1].text))
	{
		--count;
	}
	return count;
}

/** The speaker of this name, 0 if it has none (a line that names nobody it lists). */
inline dialog_speaker_t*
DialogFindSpeaker(dialog_asset_t *dialog, name_t name)
{
	for(u32 idx = 0;
		!NameIsNone(name) && (idx < ArrayCount(dialog->speakers));
		++idx)
	{
		dialog_speaker_t *speaker = &dialog->speakers[idx];
		if(NameEquals(speaker->name, name))
		{
			return speaker;
		}
	}
	return 0;
}
