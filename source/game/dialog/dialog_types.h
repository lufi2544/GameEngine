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

	MY_PROPERTY(count=speaker_count)
	dialog_speaker_t *speakers;

	MY_PROPERTY()
	u32 speaker_count;

	MY_PROPERTY(count=line_count)
	dialog_line_t *lines;

	MY_PROPERTY()
	u32 line_count;
};

/** The speaker of this name, 0 if it has none (a line that names nobody it lists). */
inline dialog_speaker_t*
DialogFindSpeaker(dialog_asset_t *dialog, name_t name)
{
	for(u32 idx = 0;
		idx < dialog->speaker_count;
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
