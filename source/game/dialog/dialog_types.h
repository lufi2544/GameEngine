/* date = December 21st 2026 */

/* A dialog: who speaks and what each says, in order (asset Dialog, data/dialogs/). Made with the Data Asset Inspector, or from the .txt of that
 * folder (dialog_import.h); the dialog player
 * (dialog_player.h) shows it, letter by letter, in the widget it names. */

/* One who speaks in it: the name its lines say, and the colour of that name on screen. */
MY_STRUCT()
struct dialog_speaker_t
{
	MY_PROPERTY(Required)
	name_t name;

	MY_PROPERTY()
	color_t color; // all zero, as it is made: white (DialogSpeakerColor)
};

/* One line: who says it (a speaker's name) and what. */
MY_STRUCT()
struct dialog_line_t
{
	MY_PROPERTY()
	name_t speaker;

	MY_PROPERTY(Required)
	name_t text;
};

MY_STRUCT(DataAsset=Dialog, Import=(txt, dialogs))
struct dialog_asset_t
{
	MY_PROPERTY()
	name_t source; // the text it was made from, that is where it is changed; none: made in the editor

	MY_PROPERTY()
	soft_asset_t widget; // the widget it is shown in (its elements called speaker, text and next: DialogWidgetId)

	MY_PROPERTY(ConfigSize)
	dialog_speaker_t speakers[DIALOG_SPEAKERS_MAX]; // data/game_sizes.config; an empty one (no name) is none

	MY_PROPERTY(ConfigSize, Required)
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

/** What the name of who speaks is drawn with: never transparent. White for nobody of its speakers, and for one whose colour nobody has set. */
inline color_t
DialogSpeakerColor(dialog_speaker_t *speaker)
{
	color_t color = speaker ? speaker->color : color_t{};
	if((color.r == 0.0f) && (color.g == 0.0f) && (color.b == 0.0f) && (color.a == 0.0f))
	{
		color = { 1.0f, 1.0f, 1.0f, 1.0f };
	}
	if(color.a == 0.0f)
	{
		color.a = 1.0f;
	}
	return color;
}
