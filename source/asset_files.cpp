/* asset_files.h. */

#if WITH_EDITOR

/* What a file has to say from now on. */
struct asset_files_change_t
{
	char *from;       // the path
	char *to;
	char *from_level; // a level's name, with its extension ("the_drain.level"); 0 = it is not a level
	char *to_level;
	b32 b_tag;        // from and to are gameplay tags, not paths: the ones under it change too
};

/* A file that names it, with its text of before and of after. */
struct asset_files_text_t
{
	name_t path;
	buffer_t before;
	buffer_t after;
};

global_f u32
AssetFilesExtensionAt(char *name)
{
	u32 length = cstr_size(name);
	for(u32 idx = length;
		idx > 0;
		--idx)
	{
		if(name[idx - 1] == '.')
		{
			return idx - 1;
		}
	}
	return length;
}

/** If this text has "level" in it: a member that names one ("level", "start_level"). */
internal_f b32
AssetFilesSaysLevel(char *text, u32 length)
{
	for(u32 idx = 0;
		idx + 5 <= length;
		++idx)
	{
		if(bytes_compare(text + idx, (char*)"level", 5))
		{
			return true;
		}
	}
	return false;
}

/** If this text is the name of a member, or of a parameter, that has gameplay tags. */
internal_f b32
AssetFilesSaysTag(char *text, u32 length)
{
	return ((length == 3) && bytes_compare(text, (char*)"tag", 3)) || ((length == 4) && bytes_compare(text, (char*)"tags", 4));
}

/** What goes instead of a text between quotes; 0 = it stays. out_length: of the new one. out_kept: how much of the end of the old one goes after
 * it (what is under a tag: ".Boss"). */
internal_f char*
AssetFilesInstead(asset_files_change_t *change, serializer_token_t *token, b32 b_says_level, b32 b_says_tag, u32 *out_length, u32 *out_kept)
{
	*out_kept = 0;
	if(change->b_tag)
	{
		u32 length = cstr_size(change->from);
		b32 b_under = b_says_tag && (token->length >= length) && bytes_compare(token->text, change->from, length) &&
		              ((token->length == length) || (token->text[length] == '.'));
		*out_length = cstr_size(change->to);
		*out_kept = b_under ? (token->length - length) : 0;
		return b_under ? change->to : 0;
	}
	if((token->length == cstr_size(change->from)) && bytes_compare(token->text, change->from, token->length))
	{
		*out_length = cstr_size(change->to);
		return change->to;
	}
	if(!b_says_level || !change->from_level)
	{
		return 0;
	}

	// By its name: with its extension (the configuration) or without it (the doors).
	u32 whole = cstr_size(change->from_level);
	u32 name = AssetFilesExtensionAt(change->from_level);
	if((token->length == whole) && bytes_compare(token->text, change->from_level, whole))
	{
		*out_length = cstr_size(change->to_level);
		return change->to_level;
	}
	if((token->length == name) && bytes_compare(token->text, change->from_level, name))
	{
		*out_length = AssetFilesExtensionAt(change->to_level);
		return change->to_level;
	}
	return 0;
}

/** The text with the new names, the rest byte by byte as it was. out: where it goes, 0 = only how much it takes (out_size). How many
 * names there were. */
internal_f u32
AssetFilesChangeText(string_table_t *string_table, buffer_t text, asset_files_change_t *change, char *out, u64 *out_size)
{
	u32 count = 0;
	u64 size = 0;
	u64 copied = 0; // of text, already in out
	serializer_token_t word = {};  // the last one without quotes: the member
	serializer_token_t named = {}; // the last one with them
	serializer_reader_t reader = SerializerReaderBegin(text, string_table);
	for(serializer_token_t token = SerializerNextToken(&reader);
		(token.type != enum_serializer_token_end) && (token.type != enum_serializer_token_error);
		token = SerializerNextToken(&reader))
	{
		if(token.type == enum_serializer_token_word)
		{
			word = token;
		}
		if(token.type != enum_serializer_token_string)
		{
			continue;
		}

		// A value of a blueprint is { name "level" text "the_drain" }: what says level is the text before.
		b32 b_value = (word.length == 4) && bytes_compare(word.text, (char*)"text", 4);
		serializer_token_t *says = b_value ? &named : &word;
		b32 b_says_level = AssetFilesSaysLevel(says->text, says->length);
		b32 b_says_tag = AssetFilesSaysTag(says->text, says->length);
		named = token;
		u32 length = 0;
		u32 kept = 0;
		char *instead = AssetFilesInstead(change, &token, b_says_level, b_says_tag, &length, &kept);
		if(!instead)
		{
			continue;
		}

		// What there is up to it, and the new name.
		u64 at = (u64)(token.text - (char*)text.data);
		if(out)
		{
			bytes_copy(out + size, (char*)text.data + copied, (u32)(at - copied));
			bytes_copy(out + size + (at - copied), instead, length);
		}
		size += (at - copied) + length;
		copied = at + token.length - kept; // what is kept goes with what comes after it
		++count;
	}
	if(out)
	{
		bytes_copy(out + size, (char*)text.data + copied, (u32)(text.size - copied));
	}
	*out_size = size + (text.size - copied);
	return count;
}

/** The files that can name an asset: every one of the registry, and the configuration's. 0 if there is no room. */
internal_f name_t*
AssetFilesAll(arena_t *arena, asset_registry_t *asset_registry, string_table_t *string_table, char *root, u32 *out_count)
{
	*out_count = 0;
	platform_directory_list_t list = {};
	if(!PlatformListDirectory(arena, root, &list) ||
	   (arena->used + (asset_registry->count + list.count + 1) * sizeof(name_t) + 16 > arena->size))
	{
		return 0;
	}
	name_t *files = push_array(arena, asset_registry->count + list.count + 1, name_t);
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		files[(*out_count)++] = asset_registry->assets[idx].path;
	}
	for(u32 idx = 0;
		idx < list.count;
		++idx)
	{
		char *name = list.entries[idx].name;
		if(!list.entries[idx].b_directory && cstr_compare(name + AssetFilesExtensionAt(name), ".config"))
		{
			char path[PLATFORM_MAX_PATH];
			files[(*out_count)++] = NameFromText(string_table, PathsJoin(path, sizeof(path), root, name));
		}
	}
	return files;
}

/** The names before and after, in the change. to: 0 = only to look for it. */
internal_f asset_files_change_t
AssetFilesChange(char *from, char *to)
{
	asset_files_change_t change = {};
	change.from = from;
	change.to = to ? to : from;
	if(cstr_compare(from + AssetFilesExtensionAt(from), ".level"))
	{
		change.from_level = EditorFileName(change.from);
		change.to_level = EditorFileName(change.to);
	}
	return change;
}

/** The files that say what this change looks for, but this one. */
internal_f b32
AssetFilesWhoSays(arena_t *arena, asset_registry_t *asset_registry, string_table_t *string_table, char *root, asset_files_change_t change, name_t path,
                  name_t **users, u32 *out_count)
{
	*users = 0;
	*out_count = 0;
	SCRATCH_ARENA(&g_memory.transient);
	u32 file_count = 0;
	name_t *files = AssetFilesAll(temp_arena, asset_registry, string_table, root, &file_count);
	if(!files)
	{
		LOG(LogEditor, Error, "No memory, or no folder %s, to look for who uses %s", root, NameText(path));
		return false;
	}

	// The ones that name it stay at the start of the list.
	b32 b_all = true;
	u32 count = 0;
	for(u32 idx = 0;
		idx < file_count;
		++idx)
	{
		SCRATCH_ARENA(&g_memory.transient);
		buffer_t text = {};
		u64 size = 0;
		if(NameEquals(files[idx], path))
		{
			continue;
		}
		if(!PlatformReadFile(temp_arena, NameText(files[idx]), &text))
		{
			LOG(LogEditor, Warning, "%s could not be read: it may use %s", NameText(files[idx]), NameText(path));
			b_all = false;
			continue;
		}
		if(AssetFilesChangeText(string_table, text, &change, 0, &size) > 0)
		{
			files[count++] = files[idx];
		}
	}
	if(count > 0)
	{
		*users = push_array(arena, count, name_t);
		bytes_copy(*users, files, count * sizeof(name_t));
	}
	*out_count = count;
	return b_all;
}

global_f b32
AssetFilesUsers(arena_t *arena, asset_registry_t *asset_registry, string_table_t *string_table, char *root, name_t path, name_t **users, u32 *out_count)
{
	return AssetFilesWhoSays(arena, asset_registry, string_table, root, AssetFilesChange(NameText(path), 0), path, users, out_count);
}

/** The change of a tag. to: 0 = only to look for it. */
internal_f asset_files_change_t
AssetFilesTagChange(char *from, char *to)
{
	asset_files_change_t change = {};
	change.from = from;
	change.to = to ? to : from;
	change.b_tag = true;
	return change;
}

global_f b32
AssetFilesTagUsers(arena_t *arena, asset_registry_t *asset_registry, string_table_t *string_table, char *root, name_t tag, name_t **users, u32 *out_count)
{
	return AssetFilesWhoSays(arena, asset_registry, string_table, root, AssetFilesTagChange(NameText(tag), 0), tag, users, out_count);
}

global_f name_t*
AssetFilesTagsOf(arena_t *arena, string_table_t *string_table, buffer_t text, u32 *out_count)
{
	// As AssetFilesChangeText goes through it: each text between quotes, and the name of who says it.
	*out_count = 0;
	u32 capacity = 256;
	if(arena->used + (capacity + 1) * sizeof(name_t) > arena->size)
	{
		return 0;
	}
	name_t *tags = push_array(arena, capacity, name_t);
	serializer_token_t word = {};
	serializer_token_t named = {};
	serializer_reader_t reader = SerializerReaderBegin(text, string_table);
	for(serializer_token_t token = SerializerNextToken(&reader);
		(token.type != enum_serializer_token_end) && (token.type != enum_serializer_token_error);
		token = SerializerNextToken(&reader))
	{
		if(token.type == enum_serializer_token_word)
		{
			word = token;
		}
		if(token.type != enum_serializer_token_string)
		{
			continue;
		}
		b32 b_value = (word.length == 4) && bytes_compare(word.text, (char*)"text", 4);
		serializer_token_t says = b_value ? named : word;
		named = token;
		if(!AssetFilesSaysTag(says.text, says.length) || (token.length == 0) || (token.length >= GAMEPLAY_TAG_LENGTH_MAX))
		{
			continue;
		}

		// Each one once.
		char tag_text[GAMEPLAY_TAG_LENGTH_MAX];
		text_format(tag_text, sizeof(tag_text), "%.*s", (s32)token.length, token.text);
		name_t tag = NameFromText(string_table, tag_text);
		b32 b_there = false;
		for(u32 idx = 0;
			idx < *out_count;
			++idx)
		{
			b_there = b_there || NameEquals(tags[idx], tag);
		}
		if(!b_there && (*out_count < capacity))
		{
			tags[(*out_count)++] = tag;
		}
	}
	return tags;
}

/** The path of the asset with its new name. False, with the reason, if it cannot be called so. */
internal_f b32
AssetFilesNewPath(char *path, char *new_name, char *out, char *reason)
{
	char *extension = path + AssetFilesExtensionAt(path);
	u32 folder_length = (u32)(EditorFileName(path) - path);
	u32 length = cstr_size(new_name);
	u32 extension_length = cstr_size(extension);

	// Written with its extension: that is not part of the name.
	if((length > extension_length) && cstr_compare(new_name + length - extension_length, extension))
	{
		length -= extension_length;
	}
	if(length == 0)
	{
		text_format(reason, ASSET_FILES_REASON_MAX, "it needs a name");
		return false;
	}
	if(folder_length + length + extension_length + 16 > PLATFORM_MAX_PATH) // and what the files written aside add
	{
		text_format(reason, ASSET_FILES_REASON_MAX, "the name is too long for a file");
		return false;
	}
	text_format(out, PLATFORM_MAX_PATH, "%.*s%.*s%s", (s32)folder_length, path, (s32)length, new_name, extension);
	b32 b_only_case = (cstr_size(out) == cstr_size(path));
	for(u32 idx = 0;
		out[idx];
		++idx)
	{
		if((idx >= folder_length) && !AssetFileIsNameChar(out[idx]))
		{
			out[idx] = '_'; // as the new assets'
		}
		b_only_case = b_only_case && (EditorBrowserLowerCase(out[idx]) == EditorBrowserLowerCase(path[idx]));
	}
	if(cstr_compare(out, path))
	{
		text_format(reason, ASSET_FILES_REASON_MAX, "it is already called that");
		return false;
	}
	if(!b_only_case && PlatformFileExists(out)) // with other capitals the disk says it is there: it is itself
	{
		text_format(reason, ASSET_FILES_REASON_MAX, "%s is already there", EditorFileName(out));
		return false;
	}
	return true;
}

/** Where the new text of a file waits. */
internal_f void
AssetFilesAside(name_t path, char *out)
{
	text_format(out, PLATFORM_MAX_PATH, "%s.renaming", NameText(path));
}

/** The files that name the asset, with their texts of before and after. False, with the reason, if one cannot be read or they do not fit. */
internal_f b32
AssetFilesRead(arena_t *arena, name_t *files, u32 file_count, string_table_t *string_table, asset_files_change_t *change, asset_files_text_t *texts,
               u32 *text_count, char *reason)
{
	*text_count = 0;
	for(u32 idx = 0;
		idx < file_count;
		++idx)
	{
		// Read into what is left; given back if it does not name it.
		u64 used = arena->used;
		buffer_t before = {};
		if(!PlatformReadFile(arena, NameText(files[idx]), &before))
		{
			text_format(reason, ASSET_FILES_REASON_MAX, "%s could not be read, and it may use it", EditorFileName(NameText(files[idx])));
			return false;
		}
		u64 size = 0;
		if(AssetFilesChangeText(string_table, before, change, 0, &size) == 0)
		{
			arena->used = used;
			continue;
		}
		if(arena->used + size + 16 > arena->size)
		{
			text_format(reason, ASSET_FILES_REASON_MAX, "there is no memory for the files that use it");
			return false;
		}
		asset_files_text_t *text = &texts[(*text_count)++];
		text->path = files[idx];
		text->before = before;
		text->after = create_buffer(arena, (u32)size);
		AssetFilesChangeText(string_table, before, change, (char*)text->after.data, &size);
	}
	return true;
}

/** The files with their new text, and the asset with its new name (from 0: only the texts). False if something failed: then all is as it was. */
internal_f b32
AssetFilesApply(asset_files_text_t *texts, u32 count, char *from, char *to, char *reason)
{
	// Aside first: what can fail (the disk full, a folder that is only read) fails before anything changes.
	char aside[PLATFORM_MAX_PATH];
	u32 written = 0;
	while(written < count)
	{
		AssetFilesAside(texts[written].path, aside);
		if(!PlatformWriteFile(aside, texts[written].after.data, texts[written].after.size))
		{
			text_format(reason, ASSET_FILES_REASON_MAX, "%s could not be written", EditorFileName(NameText(texts[written].path)));
			break;
		}
		++written;
	}

	// Each one in its place, and the asset the last.
	u32 placed = 0;
	while((written == count) && (placed < count))
	{
		AssetFilesAside(texts[placed].path, aside);
		if(!PlatformRenameFile(aside, NameText(texts[placed].path)))
		{
			text_format(reason, ASSET_FILES_REASON_MAX, "%s could not be changed", EditorFileName(NameText(texts[placed].path)));
			break;
		}
		++placed;
	}
	if((written == count) && (placed == count))
	{
		if(!from || PlatformRenameFile(from, to))
		{
			return true;
		}
		text_format(reason, ASSET_FILES_REASON_MAX, "%s could not be renamed: another program may have it", EditorFileName(from));
	}

	// Back: the ones in their place with their text of before, the ones aside away.
	for(u32 idx = 0;
		idx < written;
		++idx)
	{
		if(idx >= placed)
		{
			AssetFilesAside(texts[idx].path, aside);
			PlatformDeleteFile(aside);
		}
		else if(!PlatformWriteFile(NameText(texts[idx].path), texts[idx].before.data, texts[idx].before.size))
		{
			LOG(LogEditor, Error, "%s could NOT be put back: it names %s, that is not there", NameText(texts[idx].path), to);
		}
	}
	return false;
}

/** The text a Data Asset was made from (editor_text_import.h), if it is still there: it is what gives it its name. None = it has none. */
internal_f name_t
AssetFilesTextOf(engine_shared_data_t *shared_data, asset_t *asset, void **out_data, arena_t *arena)
{
	if(!AssetTypeIsDataAsset(asset->type))
	{
		return NAME_NONE;
	}
	type_definition *type = ReflectionFindType(AssetTypeDesc(asset->type)->meta_type);
	void *data = push_size_zeroed(arena, type->size);
	char error[SERIALIZER_ERROR_MAX];
	name_t *source = AssetFileTextSource(asset->type, data);
	if(!source || !AssetFileLoadReflected(shared_data, NameText(asset->path), asset->type, data, error))
	{
		return NAME_NONE;
	}
	*out_data = data;
	return PlatformFileExists(NameText(*source)) ? *source : NAME_NONE;
}

global_f b32
AssetFilesRename(arena_t *arena, engine_shared_data_t *shared_data, char *root, name_t path, char *new_name, asset_files_renamed_t *renamed)
{
	TRACE(AssetFilesRename);
	*renamed = {};
	SCRATCH_ARENA(&g_memory.transient);
	asset_registry_t *asset_registry = SUBSYSTEM(shared_data, AssetRegistry);
	string_table_t *string_table = SUBSYSTEM(shared_data, StringTable);
	asset_t *asset = AssetRegistryFind(asset_registry, path);
	if(!asset)
	{
		text_format(renamed->reason, sizeof(renamed->reason), "it is not there any more");
		return false;
	}
	char to[PLATFORM_MAX_PATH];
	if(!AssetFilesNewPath(NameText(path), new_name, to, renamed->reason))
	{
		return false;
	}
	void *data = 0;
	name_t source = AssetFilesTextOf(shared_data, asset, &data, temp_arena);
	if(!NameIsNone(source))
	{
		text_format(renamed->reason, sizeof(renamed->reason), "its name is the one it has in %s: change it there", EditorFileName(NameText(source)));
		return false;
	}

	// Who names it, and what each one will say.
	asset_files_change_t change = AssetFilesChange(NameText(path), to);
	u32 file_count = 0;
	name_t *files = AssetFilesAll(temp_arena, asset_registry, string_table, root, &file_count);
	if(!files || (temp_arena->used + file_count * sizeof(asset_files_text_t) + 16 > temp_arena->size))
	{
		text_format(renamed->reason, sizeof(renamed->reason), "the files that use it could not be looked at");
		return false;
	}
	asset_files_text_t *texts = push_array(temp_arena, file_count, asset_files_text_t);
	u32 text_count = 0;
	if(!AssetFilesRead(temp_arena, files, file_count, string_table, &change, texts, &text_count, renamed->reason) ||
	   !AssetFilesApply(texts, text_count, NameText(path), to, renamed->reason))
	{
		return false;
	}

	// What changed, for whoever has them open. The asset itself, if it names itself, has its new name now.
	renamed->path = NameFromText(string_table, to);
	renamed->changed = push_array(arena, text_count + 1, name_t);
	for(u32 idx = 0;
		idx < text_count;
		++idx)
	{
		if(!NameEquals(texts[idx].path, path))
		{
			renamed->changed[renamed->changed_count++] = texts[idx].path;
		}
	}
	LOG(LogEditor, Log, "%s is %s now: %u files changed with it", NameText(path), to, renamed->changed_count);
	return true;
}

global_f b32
AssetFilesRenameTag(arena_t *arena, engine_shared_data_t *shared_data, char *root, gameplay_tags_t *gameplay_tags, name_t tag, char *new_text,
                    asset_files_renamed_t *renamed)
{
	TRACE(AssetFilesRenameTag);
	*renamed = {};
	SCRATCH_ARENA(&g_memory.transient);
	string_table_t *string_table = SUBSYSTEM(shared_data, StringTable);

	// The list first, aside: if the name is not good, nothing is looked at.
	gameplay_tags_t *list = push_struct(temp_arena, gameplay_tags_t);
	*list = *gameplay_tags;
	if(!GameplayTagsRename(list, tag, new_text, renamed->reason))
	{
		return false;
	}

	// The files that say it, and what each one will say.
	asset_files_change_t change = AssetFilesTagChange(NameText(tag), new_text);
	u32 file_count = 0;
	name_t *files = AssetFilesAll(temp_arena, SUBSYSTEM(shared_data, AssetRegistry), string_table, root, &file_count);
	if(!files || (temp_arena->used + (file_count + 1) * sizeof(asset_files_text_t) + 16 > temp_arena->size))
	{
		text_format(renamed->reason, sizeof(renamed->reason), "the files that use it could not be looked at");
		return false;
	}
	asset_files_text_t *texts = push_array(temp_arena, file_count + 1, asset_files_text_t);
	u32 text_count = 0;
	if(!AssetFilesRead(temp_arena, files, file_count, string_table, &change, texts, &text_count, renamed->reason))
	{
		return false;
	}

	// And the file of the list, with them: all or none.
	asset_files_text_t *own = &texts[text_count];
	own->path = NameFromText(string_table, gameplay_tags->path);
	b32 b_read = PlatformReadFile(temp_arena, gameplay_tags->path, &own->before) && (temp_arena->used + GAMEPLAY_TAGS_FILE_SIZE + 16 <= temp_arena->size);
	serializer_writer_t writer = {};
	if(b_read)
	{
		writer = SerializerWriterBegin(temp_arena, GAMEPLAY_TAGS_FILE_SIZE);
	}
	if(!b_read || !GameplayTagsWriteText(list, &writer))
	{
		text_format(renamed->reason, sizeof(renamed->reason), "%s could not be read, or there is no memory for it", EditorFileName(gameplay_tags->path));
		return false;
	}
	own->after = SerializerWriterResult(&writer);
	if(!AssetFilesApply(texts, text_count + 1, 0, gameplay_tags->path, renamed->reason))
	{
		return false;
	}
	*gameplay_tags = *list;
	PlatformFileWriteTime(gameplay_tags->path, &gameplay_tags->write_time);

	// What changed, for whoever has them open.
	renamed->path = NameFromText(string_table, new_text);
	renamed->changed = push_array(arena, text_count + 1, name_t);
	for(u32 idx = 0;
		idx < text_count;
		++idx)
	{
		renamed->changed[renamed->changed_count++] = texts[idx].path;
	}
	LOG(LogEditor, Log, "The tag %s is %s now: %u files changed with it", NameText(tag), new_text, renamed->changed_count);
	return true;
}

global_f name_t
AssetFilesDuplicate(engine_shared_data_t *shared_data, name_t path, char **reason)
{
	SCRATCH_ARENA(&g_memory.transient);
	*reason = "it is not there any more";
	asset_t *asset = AssetRegistryFind(SUBSYSTEM(shared_data, AssetRegistry), path);
	if(!asset)
	{
		return NAME_NONE;
	}

	// The next free name beside it.
	char *text = NameText(path);
	char *file_name = EditorFileName(text);
	char folder[PLATFORM_MAX_PATH];
	char name[PLATFORM_MAX_PATH];
	char copy[PLATFORM_MAX_PATH];
	text_format(folder, sizeof(folder), "%.*s", (s32)(file_name - text), text);
	text_format(name, sizeof(name), "%.*s", (s32)AssetFilesExtensionAt(file_name), file_name);
	if(!AssetFileNewPath(copy, folder, name, reason, file_name + AssetFilesExtensionAt(file_name)))
	{
		return NAME_NONE;
	}

	// One made from a text is written without it: the next import would not know what to do with two.
	*reason = "the file could not be written";
	void *data = 0;
	name_t source = AssetFilesTextOf(shared_data, asset, &data, temp_arena);
	b32 b_written = false;
	if(NameIsNone(source))
	{
		b_written = PlatformCopyFile(text, copy);
	}
	else
	{
		*AssetFileTextSource(asset->type, data) = NAME_NONE;
		b_written = AssetFileSaveReflected(copy, asset->type, data);
	}
	return b_written ? NameFromText(SUBSYSTEM(shared_data, StringTable), copy) : NAME_NONE;
}

global_f name_t
AssetFilesMadeFrom(engine_shared_data_t *shared_data, name_t path)
{
	SCRATCH_ARENA(&g_memory.transient);
	asset_t *asset = AssetRegistryFind(SUBSYSTEM(shared_data, AssetRegistry), path);
	if(!asset)
	{
		return NAME_NONE;
	}
	void *data = 0;
	name_t source = AssetTypeIsDataAsset(asset->type) ? AssetFilesTextOf(shared_data, asset, &data, temp_arena) : AssetFileSource(&asset->desc);
	return (!NameIsNone(source) && PlatformFileExists(NameText(source))) ? source : NAME_NONE;
}

global_f name_t
AssetFilesDelete(engine_shared_data_t *shared_data, char *root, name_t path, char *reason)
{
	TRACE(AssetFilesDelete);
	SCRATCH_ARENA(&g_memory.transient);
	asset_registry_t *asset_registry = SUBSYSTEM(shared_data, AssetRegistry);
	string_table_t *string_table = SUBSYSTEM(shared_data, StringTable);
	char *text = NameText(path);
	u32 root_length = cstr_size(root);
	if(!AssetRegistryFind(asset_registry, path) || (NameSize(path) <= root_length) || !bytes_compare(text, root, root_length))
	{
		text_format(reason, ASSET_FILES_REASON_MAX, "it is not there any more");
		return NAME_NONE;
	}

	// Asked now, not when the box opened: nothing is left naming what is not there.
	name_t *users = 0;
	u32 user_count = 0;
	if(!AssetFilesUsers(temp_arena, asset_registry, string_table, root, path, &users, &user_count))
	{
		text_format(reason, ASSET_FILES_REASON_MAX, "a file could not be read, and it may use it: see Log (F1)");
		return NAME_NONE;
	}
	if(user_count > 0)
	{
		text_format(reason, ASSET_FILES_REASON_MAX, "%s uses it", EditorFileName(NameText(users[0])));
		return NAME_NONE;
	}

	// Its name there says its folders too.
	char folder[PLATFORM_MAX_PATH];
	char name[PLATFORM_MAX_PATH];
	text_format(name, sizeof(name), "%s", text + root_length);
	for(u32 idx = 0;
		name[idx];
		++idx)
	{
		name[idx] = (name[idx] == '/') ? '~' : name[idx];
	}
	if(!PathsJoin(folder, sizeof(folder), root, (char*)ASSET_FILES_TRASH) || !PlatformCreateDirectory(folder) ||
	   (cstr_size(folder) + cstr_size(name) + 8 > PLATFORM_MAX_PATH))
	{
		text_format(reason, ASSET_FILES_REASON_MAX, "%s could not be made", folder);
		return NAME_NONE;
	}

	// The first free one: another one with the same name may have been deleted before.
	char trash[PLATFORM_MAX_PATH];
	text_format(trash, sizeof(trash), "%s/%s", folder, name);
	u32 number = 2;
	while(PlatformFileExists(trash) && (number <= ASSET_FILES_TRASH_SAME))
	{
		text_format(trash, sizeof(trash), "%s/%s~%u", folder, name, number++);
	}
	if(PlatformFileExists(trash) || !PlatformRenameFile(text, trash))
	{
		text_format(reason, ASSET_FILES_REASON_MAX, "it could not be moved to %s", folder);
		return NAME_NONE;
	}
	LOG(LogEditor, Log, "%s deleted: it is %s", text, trash);
	return NameFromText(string_table, trash);
}

global_f b32
AssetFilesPutBack(name_t trash, name_t path, char *reason)
{
	if(PlatformFileExists(NameText(path)))
	{
		text_format(reason, ASSET_FILES_REASON_MAX, "there is another one with its name now");
		return false;
	}
	if(!PlatformRenameFile(NameText(trash), NameText(path)))
	{
		text_format(reason, ASSET_FILES_REASON_MAX, "%s could not be moved", NameText(trash));
		return false;
	}
	LOG(LogEditor, Log, "%s is back", NameText(path));
	return true;
}

#endif // WITH_EDITOR
