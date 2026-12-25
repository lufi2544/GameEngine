/* date = December 21st 2026 */

static const widget_element_name_desc_t k_dialog_widget_names[] =
{
	{ DialogWidgetId_Speaker, "speaker" },
	{ DialogWidgetId_Text,    "text"    },
	{ DialogWidgetId_Next,    "next"    },
};
static_assert((ArrayCount(k_dialog_widget_names)) == DialogWidgetId_Num, "A name per element of a dialog's widget, in enum order");

internal_f b32
DialogIsActive(dialog_player_t *dialog_player)
{
	return !NameIsNone(dialog_player->dialog.path);
}

internal_f void
DialogStop(engine_shared_data_t *shared_data, dialog_player_t *dialog_player)
{
	if(dialog_player->widget.value != 0)
	{
		WidgetManagerDestroy(SUBSYSTEM(shared_data, WidgetManager), dialog_player->widget);
	}
	*dialog_player = {};
}

/** Its widget shows the line as far as it has been said. */
internal_f void
DialogShow(engine_shared_data_t *shared_data, dialog_player_t *dialog_player, dialog_asset_t *dialog)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	dialog_line_t *line = &ARRAY_AT(dialog->lines, dialog_player->line);
	dialog_speaker_t *speaker = DialogFindSpeaker(dialog, line->speaker);
	WidgetManagerSetText(widget_manager, dialog_player->widget, DialogWidgetId_Speaker, NameText(line->speaker));
	color_t white = { 1.0f, 1.0f, 1.0f, 1.0f };
	WidgetManagerSetColor(widget_manager, dialog_player->widget, DialogWidgetId_Speaker, speaker ? speaker->color : white);

	// The whole line, so that its lines on screen are always cut at the same words; and how much of it has been said.
	WidgetManagerSetText(widget_manager, dialog_player->widget, DialogWidgetId_Text, NameText(line->text));
	WidgetManagerSetTextLetters(widget_manager, dialog_player->widget, DialogWidgetId_Text, (u32)dialog_player->letters);
	WidgetManagerSetVisible(widget_manager, dialog_player->widget, DialogWidgetId_Next, dialog_player->letters >= (f32)NameSize(line->text));
}

internal_f b32
DialogStart(engine_shared_data_t *shared_data, dialog_player_t *dialog_player, soft_asset_t dialog)
{
	DialogStop(shared_data, dialog_player);
	dialog_asset_t *asset = ASSET_GET(shared_data, dialog, Dialog); // it says why not
	if(!asset)
	{
		return false;
	}
	if(DialogLineCount(asset) == 0)
	{
		LOG(LogGame, Warning, "%s has no lines: nothing to say", NameText(dialog.path));
		return false;
	}
	// Its widget; one that says none (a new dialog) is said in the usual one.
	name_t configured = GameConfig(shared_data)->dialog.widget;
	char *widget_path = !NameIsNone(asset->widget.path) ? NameText(asset->widget.path) : !NameIsNone(configured) ? NameText(configured) : (char*)DIALOG_WIDGET_DEFAULT;
	widget_handle_t widget = WidgetManagerSpawn(SUBSYSTEM(shared_data, WidgetManager), SUBSYSTEM(shared_data, PlayerController),
	                                            widget_path, WIDGET_HANDLE_NONE, 0,
	                                            (widget_element_name_desc_t*)k_dialog_widget_names, ArrayCount(k_dialog_widget_names));
	if(widget.value == 0)
	{
		LOG(LogGame, Warning, "%s: its widget (%s) could not be made", NameText(dialog.path), widget_path);
		return false;
	}
	dialog_player->dialog = dialog;
	dialog_player->widget = widget;
	DialogShow(shared_data, dialog_player, asset);
	return true;
}

internal_f void
DialogUpdate(engine_shared_data_t *shared_data, dialog_player_t *dialog_player, b32 b_advance, f32 dt)
{
	if(!DialogIsActive(dialog_player))
	{
		return;
	}
	TRACE(DialogUpdate);
	// Asked for every frame: kept by the engine, and read again if its file changes (its lines may be others).
	dialog_asset_t *dialog = ASSET_GET(shared_data, dialog_player->dialog, Dialog);
	// Over when its file changed and has no line where it was.
	if(!dialog || (dialog_player->line >= DialogLineCount(dialog)))
	{
		DialogStop(shared_data, dialog_player);
		return;
	}

	u32 length = NameSize(ARRAY_AT(dialog->lines, dialog_player->line).text);
	b32 b_whole = dialog_player->letters >= (f32)length;
	dialog_player->letters += dt * DIALOG_LETTERS_PER_SECOND;
	if(b_advance)
	{
		if(!b_whole)
		{
			dialog_player->letters = (f32)length; // the first press ends the line...
		}
		else
		{
			// ... the next one goes on.
			dialog_player->line += 1;
			dialog_player->letters = 0.0f;
			if(dialog_player->line >= DialogLineCount(dialog))
			{
				DialogStop(shared_data, dialog_player);
				return;
			}
		}
	}
	DialogShow(shared_data, dialog_player, dialog);
}
