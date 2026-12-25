/* date = December 25th 2026 */

/* What the programs people write with put by themselves, and what it is here. Never longer than what it was. */
struct dialog_import_letter_t
{
	const char *written; // UTF-8
	const char *plain;
};
static const dialog_import_letter_t k_dialog_import_letters[] =
{
	{ "\xEF\xBB\xBF", ""    }, // the mark at the start of a file of Windows
	{ "\xE2\x80\x9C", "\""  }, // the quotes that open and close
	{ "\xE2\x80\x9D", "\""  },
	{ "\xE2\x80\x98", "'"   },
	{ "\xE2\x80\x99", "'"   },
	{ "\xE2\x80\xA6", "..." }, // the three dots in one letter
	{ "\xE2\x80\x93", "-"   }, // the long dashes
	{ "\xE2\x80\x94", "-"   },
	{ "\xC2\xA0",     " "   }, // the space that does not break
	{ "\t",           " "   },
};

/* What is being read: the line, and what the ones before left. */
struct dialog_importer_t
{
	dialog_import_t *import;
	string_table_t *string_table;
	char *line;          // the one that is read, without its end
	u32 length;
	u32 number;          // from 1
	dialog_speaker_t cast[DIALOG_IMPORT_CAST_MAX]; // the ones with a colour, at the top
	u32 cast_count;
	dialog_imported_t *current; // the dialog that is being written, 0 = none yet
	u32 line_count;             // ... and the lines it has
	char said[WIDGET_TEXT_MAX]; // the last of them, that the next line of the text can go on with
	u32 said_length;            // 0 = none
};

/** Something is wrong, and it is said once: the first thing. Always false. */
internal_f b32
DialogImportFail(dialog_import_t *import, u32 line, char *format, ...)
{
	import->error_line = line;
	import->count = 0;
	va_list args;
	va_start(args, format);
	text_format_args(import->error, sizeof(import->error), format, args);
	va_end(args);
	return false;
}

/** The same text with the plain letters, in the arena: what is read afterwards. */
internal_f char*
DialogImportPlainText(arena_t *arena, char *text, u32 size, u32 *plain_size)
{
	char *plain = (char*)push_size(arena, size + 1);
	u32 length = 0;
	u32 at = 0;
	while(at < size)
	{
		b32 b_replaced = false;
		for(u32 idx = 0;
			(idx < ArrayCount(k_dialog_import_letters)) && !b_replaced;
			++idx)
		{
			char *written = (char*)k_dialog_import_letters[idx].written;
			char *by = (char*)k_dialog_import_letters[idx].plain;
			u32 written_size = cstr_size(written);
			if((at + written_size <= size) && bytes_compare(text + at, written, written_size))
			{
				bytes_copy(plain + length, by, cstr_size(by));
				length += cstr_size(by);
				at += written_size;
				b_replaced = true;
			}
		}
		if(!b_replaced)
		{
			plain[length++] = text[at++];
		}
	}
	plain[length] = 0;
	*plain_size = length;
	return plain;
}

/** Without the spaces at its two ends. */
internal_f char*
DialogImportTrim(char *text, u32 *length)
{
	while((*length > 0) && (text[0] == ' '))
	{
		++text;
		--*length;
	}
	while((*length > 0) && (text[*length - 1] == ' '))
	{
		--*length;
	}
	return text;
}

/** A name of who speaks, or of a dialog: it fits, as its length was looked at before. */
internal_f name_t
DialogImportName(dialog_importer_t *importer, char *text, u32 length)
{
	char name[DIALOG_IMPORT_NAME_MAX];
	text_format(name, sizeof(name), "%.*s", (s32)length, text);
	return NameFromText(importer->string_table, name);
}

/** The place of a letter in the line, its length if it is not there. */
internal_f u32
DialogImportFindLetter(char *text, u32 length, char letter)
{
	u32 at = 0;
	while((at < length) && (text[at] != letter))
	{
		++at;
	}
	return at;
}

/** 0..15, or 16 if it is not a digit of a colour. */
internal_f u32
DialogImportHexDigit(char letter)
{
	u32 digit = 16;
	if((letter >= '0') && (letter <= '9'))
	{
		digit = letter - '0';
	}
	else if((letter >= 'a') && (letter <= 'f'))
	{
		digit = 10 + letter - 'a';
	}
	else if((letter >= 'A') && (letter <= 'F'))
	{
		digit = 10 + letter - 'A';
	}
	return digit;
}

/** "Kira = #FF73BF": one of the ones who speak. */
internal_f b32
DialogImportCast(dialog_importer_t *importer, u32 equals)
{
	dialog_import_t *import = importer->import;
	u32 name_length = equals;
	char *name = DialogImportTrim(importer->line, &name_length);
	u32 color_length = importer->length - equals - 1;
	char *color = DialogImportTrim(importer->line + equals + 1, &color_length);
	if((name_length == 0) || (name_length >= DIALOG_IMPORT_NAME_MAX))
	{
		return DialogImportFail(import, importer->number, (char*)"a name goes before the =, of %u letters at most", DIALOG_IMPORT_NAME_MAX - 1);
	}

	// Red, green and blue: two digits each.
	u32 digits[6] = {};
	b32 b_color = (color_length == 1 + ArrayCount(digits)) && (color[0] == '#');
	for(u32 idx = 0;
		b_color && (idx < ArrayCount(digits));
		++idx)
	{
		digits[idx] = DialogImportHexDigit(color[1 + idx]);
		b_color = (digits[idx] < 16);
	}
	if(!b_color)
	{
		return DialogImportFail(import, importer->number, (char*)"a colour is # and six digits, from 0 to F: %.*s = #FF73BF", (s32)name_length, name);
	}

	name_t speaker = DialogImportName(importer, name, name_length);
	for(u32 idx = 0;
		idx < importer->cast_count;
		++idx)
	{
		if(NameEquals(importer->cast[idx].name, speaker))
		{
			return DialogImportFail(import, importer->number, (char*)"%s has a colour already", NameText(speaker));
		}
	}
	if(importer->cast_count == ArrayCount(importer->cast))
	{
		return DialogImportFail(import, importer->number, (char*)"there are more than %u names in the file: put some of the dialogs in another one",
		                        (u32)ArrayCount(importer->cast));
	}
	dialog_speaker_t *added = &importer->cast[importer->cast_count++];
	added->name = speaker;
	added->color = { (digits[0] * 16 + digits[1]) / 255.0f, (digits[2] * 16 + digits[3]) / 255.0f, (digits[4] * 16 + digits[5]) / 255.0f, 1.0f };
	return true;
}

/** The dialog that was being written is over: it has to say something. */
internal_f b32
DialogImportEndDialog(dialog_importer_t *importer)
{
	dialog_imported_t *current = importer->current;
	if(current && (importer->line_count == 0))
	{
		return DialogImportFail(importer->import, current->line, (char*)"nobody says anything in %s", NameText(current->name));
	}
	return true;
}

/** "== bar_rook": another dialog begins. */
internal_f b32
DialogImportBeginDialog(dialog_importer_t *importer)
{
	if(!DialogImportEndDialog(importer))
	{
		return false;
	}

	// Its name, that is the one of a file: letters, numbers, - and _. The == can also close it.
	dialog_import_t *import = importer->import;
	char *name = importer->line;
	u32 length = importer->length;
	while((length > 0) && (name[0] == '='))
	{
		++name;
		--length;
	}
	while((length > 0) && ((name[length - 1] == '=') || (name[length - 1] == ' ')))
	{
		--length;
	}
	name = DialogImportTrim(name, &length);
	b32 b_valid = (length > 0) && (length < DIALOG_IMPORT_NAME_MAX);
	for(u32 idx = 0;
		b_valid && (idx < length);
		++idx)
	{
		char letter = name[idx];
		b_valid = ((letter >= 'a') && (letter <= 'z')) || ((letter >= '0') && (letter <= '9')) || (letter == '_') || (letter == '-');
	}
	if(!b_valid)
	{
		return DialogImportFail(import, importer->number, (char*)"the name of a dialog goes after ==, with small letters, numbers and _: == bar_rook");
	}

	name_t dialog_name = DialogImportName(importer, name, length);
	for(u32 idx = 0;
		idx < import->count;
		++idx)
	{
		if(NameEquals(import->dialogs[idx].name, dialog_name))
		{
			return DialogImportFail(import, importer->number, (char*)"there is a %s already, in line %u", NameText(dialog_name), import->dialogs[idx].line);
		}
	}
	importer->current = &import->dialogs[import->count++]; // there is room: they were counted
	importer->current->name = dialog_name;
	importer->current->line = importer->number;
	importer->line_count = 0;
	importer->said_length = 0;
	return true;
}

/** More of what is being said: the whole line of the dialog, from the start, is the new text. */
internal_f b32
DialogImportSay(dialog_importer_t *importer, char *text, u32 length)
{
	u32 space = (importer->said_length > 0) ? 1 : 0;
	if(importer->said_length + space + length >= sizeof(importer->said))
	{
		return DialogImportFail(importer->import, importer->number, (char*)"it is too long, %u letters at most: say the rest in another line",
		                        (u32)sizeof(importer->said) - 1);
	}
	if(space)
	{
		importer->said[importer->said_length++] = ' ';
	}
	bytes_copy(importer->said + importer->said_length, text, length);
	importer->said_length += length;
	importer->said[importer->said_length] = 0;
	return true;
}

/** What is being said is whole: into its line. */
internal_f void
DialogImportEndLine(dialog_importer_t *importer)
{
	if(importer->said_length > 0)
	{
		importer->current->dialog.lines[importer->line_count - 1].text = NameFromText(importer->string_table, importer->said);
		importer->said_length = 0;
	}
}

/** "Rook: You again.": who, and what. */
internal_f b32
DialogImportSpeech(dialog_importer_t *importer)
{
	dialog_import_t *import = importer->import;
	u32 colon = DialogImportFindLetter(importer->line, importer->length, ':');
	u32 who_length = colon;
	char *who = DialogImportTrim(importer->line, &who_length);
	if((colon == importer->length) || (who_length == 0) || (who_length >= DIALOG_IMPORT_NAME_MAX))
	{
		return DialogImportFail(import, importer->number, (char*)"nobody says this: write who, \"Rook: ...\", or begin with spaces to go on with the line before");
	}
	u32 text_length = importer->length - colon - 1;
	char *text = DialogImportTrim(importer->line + colon + 1, &text_length);
	if(text_length == 0)
	{
		return DialogImportFail(import, importer->number, (char*)"%.*s says nothing", (s32)who_length, who);
	}

	// Who: one of the top. One that is not there is, most of the times, a name with a letter wrong.
	name_t speaker = DialogImportName(importer, who, who_length);
	dialog_speaker_t *cast = 0;
	for(u32 idx = 0;
		idx < importer->cast_count;
		++idx)
	{
		if(NameEquals(importer->cast[idx].name, speaker))
		{
			cast = &importer->cast[idx];
		}
	}
	if(!cast)
	{
		return DialogImportFail(import, importer->number, (char*)"%s is not at the top of the file with a colour: %s = #FFFFFF", NameText(speaker),
		                        NameText(speaker));
	}

	// In this dialog, only the ones who speak in it.
	dialog_asset_t *dialog = &importer->current->dialog;
	if(!DialogFindSpeaker(dialog, speaker))
	{
		u32 free_idx = 0;
		while((free_idx < ArrayCount(dialog->speakers)) && !NameIsNone(dialog->speakers[free_idx].name))
		{
			++free_idx;
		}
		if(free_idx == ArrayCount(dialog->speakers))
		{
			return DialogImportFail(import, importer->number, (char*)"more than %u speak in %s: begin another dialog with ==", (u32)ArrayCount(dialog->speakers),
			                        NameText(importer->current->name));
		}
		dialog->speakers[free_idx] = *cast;
	}
	if(importer->line_count == ArrayCount(dialog->lines))
	{
		return DialogImportFail(import, importer->number, (char*)"%s has more than %u lines: begin another dialog with ==", NameText(importer->current->name),
		                        (u32)ArrayCount(dialog->lines));
	}
	dialog->lines[importer->line_count++].speaker = speaker;
	return DialogImportSay(importer, text, text_length);
}

/** One line of the text, whatever it is. */
internal_f b32
DialogImportLine(dialog_importer_t *importer)
{
	// A note, or nothing.
	b32 b_goes_on = (importer->length > 0) && (importer->line[0] == ' ');
	importer->line = DialogImportTrim(importer->line, &importer->length);
	if((importer->length == 0) || (!b_goes_on && (importer->line[0] == '#')))
	{
		return true;
	}

	// A letter that is not drawn yet.
	for(u32 idx = 0;
		(idx < importer->length) && (importer->import->not_drawn_line == 0);
		++idx)
	{
		if((u8)importer->line[idx] >= 0x80)
		{
			importer->import->not_drawn_line = importer->number;
		}
	}

	// It goes on with the line before; and if it does not, that one is whole.
	if(b_goes_on && (importer->said_length > 0))
	{
		return DialogImportSay(importer, importer->line, importer->length);
	}
	DialogImportEndLine(importer);

	if((importer->length >= 2) && (importer->line[0] == '=') && (importer->line[1] == '='))
	{
		return DialogImportBeginDialog(importer);
	}
	u32 equals = DialogImportFindLetter(importer->line, importer->length, '=');
	u32 colon = DialogImportFindLetter(importer->line, importer->length, ':');
	b32 b_cast = (equals < importer->length) && (equals < colon);
	if(b_cast && importer->current)
	{
		return DialogImportFail(importer->import, importer->number, (char*)"the colours go at the top, before the first ==");
	}
	if(b_cast)
	{
		return DialogImportCast(importer, equals);
	}
	if(!importer->current)
	{
		return DialogImportFail(importer->import, importer->number, (char*)"this is in no dialog: begin one before, == and its name");
	}
	return DialogImportSpeech(importer);
}

internal_f b32
DialogImportRead(arena_t *arena, string_table_t *string_table, char *text, u32 size, dialog_import_t *import)
{
	*import = {};

	// How many dialogs it can have at most: its lines that begin with =.
	u32 most = 0;
	for(u32 idx = 0;
		idx < size;
		++idx)
	{
		b32 b_first = (idx == 0) || (text[idx - 1] != '=');
		most += (b_first && (text[idx] == '=')) ? 1 : 0;
	}
	u64 needed = (u64)size + 1 + (u64)most * sizeof(dialog_imported_t) + 64;
	if(needed > arena->size - arena->used)
	{
		LOG(LogGame, Error, "No room to read a text of dialogs: %u bytes, %u dialogs", size, most);
		return DialogImportFail(import, 0, (char*)"it is too big: split it in several files");
	}

	// The structs before the text, that would leave them at any byte.
	import->dialogs = push_array_zeroed(arena, most, dialog_imported_t);
	u32 plain_size = 0;
	char *plain = DialogImportPlainText(arena, text, size, &plain_size);

	// Line by line: \n, \r\n (Windows) or \r alone (counted as \n: a line with nothing in it is nothing).
	dialog_importer_t importer = {};
	importer.import = import;
	importer.string_table = string_table;
	u32 at = 0;
	while(at < plain_size)
	{
		importer.line = plain + at;
		importer.length = 0;
		while((at < plain_size) && (plain[at] != '\n') && (plain[at] != '\r'))
		{
			++at;
			++importer.length;
		}
		b32 b_windows = (at + 1 < plain_size) && (plain[at] == '\r') && (plain[at + 1] == '\n');
		at += b_windows ? 2 : 1;
		++importer.number;
		if(!DialogImportLine(&importer))
		{
			return false;
		}
	}
	DialogImportEndLine(&importer);
	if(!DialogImportEndDialog(&importer))
	{
		return false;
	}
	if(import->count == 0)
	{
		return DialogImportFail(import, 0, (char*)"there is no dialog in it: one begins with == and its name");
	}
	return true;
}

internal_f b32
DialogImportText(engine_shared_data_t *shared_data, text_import_t *import)
{
	// What it says, or what is wrong with it.
	dialog_import_t dialogs;
	if(!DialogImportRead(import->arena, SUBSYSTEM(shared_data, StringTable), import->text, import->size, &dialogs))
	{
		import->error_line = dialogs.error_line;
		text_format(import->error, sizeof(import->error), (char*)"%s", dialogs.error);
		return false;
	}
	if(dialogs.not_drawn_line > 0)
	{
		import->warning_line = dialogs.not_drawn_line;
		text_format(import->warning, sizeof(import->warning), (char*)"it has letters that are not drawn yet (accents)");
	}

	// Each one as an asset: its name, where it is and its struct.
	if((u64)dialogs.count * sizeof(text_import_asset_t) > import->arena->size - import->arena->used)
	{
		text_format(import->error, sizeof(import->error), (char*)"it is too big: split it in several files");
		return false;
	}
	import->assets = push_array_zeroed(import->arena, dialogs.count, text_import_asset_t);
	import->count = dialogs.count;
	for(u32 idx = 0;
		idx < dialogs.count;
		++idx)
	{
		import->assets[idx].name = dialogs.dialogs[idx].name;
		import->assets[idx].line = dialogs.dialogs[idx].line;
		import->assets[idx].data = &dialogs.dialogs[idx].dialog;
	}
	return true;
}
