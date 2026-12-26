/* date = December 25th 2026 */
#if WITH_EDITOR

/** One of its messages: "bar.txt, line 5: Rok is not at the top...". Only the first one is kept; all of them are in the log. */
internal_f void
EditorTextImportSay(char *out, u32 capacity, u32 verbosity, char *path, u32 line, char *message)
{
	char text[TEXT_IMPORT_MESSAGE_MAX + 128];
	if(line > 0)
	{
		text_format(text, sizeof(text), "%s, line %u: %s", EditorFileName(path), line, message);
	}
	else
	{
		text_format(text, sizeof(text), "%s: %s", EditorFileName(path), message);
	}
	if(verbosity == LogVerbosity_Error)
	{
		LOG(LogEditor, Error, "%s", text);
	}
	else
	{
		LOG(LogEditor, Warning, "%s", text);
	}
	if(!out[0])
	{
		text_format(out, capacity, "%s", text);
	}
}

/** The text this asset file says it comes from; none if it is made by hand, or it cannot be read. */
internal_f name_t
EditorTextImportSourceOf(engine_shared_data_t *shared_data, u32 asset_type, char *path)
{
	SCRATCH_ARENA(&g_memory.transient);
	void *data = push_size_zeroed(temp_arena, ReflectionFindType(AssetTypeDesc(asset_type)->meta_type)->size);
	char error[SERIALIZER_ERROR_MAX];
	if(!AssetFileLoadReflected(shared_data, path, asset_type, data, error))
	{
		return NAME_NONE;
	}
	return *AssetFileTextSource(asset_type, data);
}

/** The assets of this class that come from this text and are not in import (0 = any of them). name: the first one. */
internal_f u32
EditorTextImportCountOthers(engine_shared_data_t *shared_data, u32 asset_type, name_t source, text_import_t *import, name_t *name)
{
	asset_registry_t *asset_registry = SUBSYSTEM(shared_data, AssetRegistry);
	u32 count = 0;
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		asset_t *asset = &asset_registry->assets[idx];
		if((asset->type != asset_type) || !NameEquals(EditorTextImportSourceOf(shared_data, asset_type, NameText(asset->path)), source))
		{
			continue;
		}

		// Is it one of those the text says now?
		b32 b_said = false;
		for(u32 said = 0;
			import && (said < import->count);
			++said)
		{
			char file_name[PLATFORM_MAX_PATH];
			text_format(file_name, sizeof(file_name), "%s" ASSET_FILE_EXTENSION, NameText(import->assets[said].name));
			b_said = b_said || cstr_compare(EditorFileName(NameText(asset->path)), file_name);
		}
		if(!b_said)
		{
			*name = (count == 0) ? asset->path : *name;
			++count;
		}
	}
	return count;
}

/** The file of an asset of the text. False if its name cannot be a file's. */
internal_f b32
EditorTextImportAssetPath(char *folder, name_t name, char *path)
{
	char *text = NameText(name);
	u32 length = cstr_size(text);
	b32 b_ok = (length > 0) && (cstr_size(folder) + length + sizeof(ASSET_FILE_EXTENSION) <= PLATFORM_MAX_PATH);
	for(u32 idx = 0;
		idx < length;
		++idx)
	{
		b_ok = b_ok && AssetFileIsNameChar(text[idx]);
	}
	if(b_ok)
	{
		text_format(path, PLATFORM_MAX_PATH, "%s%s" ASSET_FILE_EXTENSION, folder, text);
	}
	return b_ok;
}

/** The asset to its file, if the file does not say the same already. False if it could not be written. */
internal_f b32
EditorTextImportWrite(u32 asset_type, void *data, char *path, b32 *b_written)
{
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t text = {};
	if(!AssetFileWriteText(temp_arena, asset_type, data, &text))
	{
		return false;
	}
	buffer_t before = {};
	if(PlatformFileExists(path) && SerializerDiskRead(temp_arena, path, &before) && (before.size == text.size) &&
	   bytes_compare(before.data, text.data, (u32)text.size))
	{
		return true;
	}
	*b_written = true;
	return SerializerDiskWrite(path, text);
}

/** One text: read, looked at whole, and only then written. False if something is wrong (nothing was written, unless the disk failed halfway). */
internal_f b32
EditorTextImportFile(engine_shared_data_t *shared_data, asset_type_desc_t *asset_type_desc, char *folder, name_t source, editor_text_read_t *read,
                     editor_text_import_result_t *result)
{
	SCRATCH_ARENA(&g_memory.transient);
	char *source_path = NameText(source);
	result->text_count += 1;

	// What it says: the game knows.
	text_import_t import = {};
	import.asset_type = asset_type_desc->asset_type;
	import.arena = temp_arena;
	buffer_t file = {};
	if(!PlatformReadFile(temp_arena, source_path, &file))
	{
		EditorTextImportSay(result->error, sizeof(result->error), LogVerbosity_Error, source_path, 0, (char*)"it could not be read");
		return false;
	}
	import.text = (char*)file.data;
	import.size = (u32)file.size;
	if(!read(shared_data, &import))
	{
		EditorTextImportSay(result->error, sizeof(result->error), LogVerbosity_Error, source_path, import.error_line, import.error);
		return false;
	}

	// Where each one goes: a new file, or one that came from this same text.
	char path[PLATFORM_MAX_PATH];
	char message[TEXT_IMPORT_MESSAGE_MAX];
	for(u32 idx = 0;
		idx < import.count;
		++idx)
	{
		text_import_asset_t *asset = &import.assets[idx];
		message[0] = 0;
		if(!EditorTextImportAssetPath(folder, asset->name, path))
		{
			text_format(message, sizeof(message), "\"%s\" cannot be the name of a file", NameText(asset->name));
		}
		else if(PlatformFileExists(path))
		{
			name_t from = EditorTextImportSourceOf(shared_data, import.asset_type, path);
			if(NameIsNone(from))
			{
				text_format(message, sizeof(message), "there is a %s already, made in the editor: call this one something else", NameText(asset->name));
			}
			else if(!NameEquals(from, source))
			{
				text_format(message, sizeof(message), "there is a %s already, from %s: call this one something else", NameText(asset->name),
				            EditorFileName(NameText(from)));
			}
		}
		if(message[0])
		{
			EditorTextImportSay(result->error, sizeof(result->error), LogVerbosity_Error, source_path, asset->line, message);
			return false;
		}
	}

	// All of it is right: written, the ones that change.
	for(u32 idx = 0;
		idx < import.count;
		++idx)
	{
		text_import_asset_t *asset = &import.assets[idx];
		*AssetFileTextSource(import.asset_type, asset->data) = source;
		EditorTextImportAssetPath(folder, asset->name, path);
		b32 b_written = false;
		if(!EditorTextImportWrite(import.asset_type, asset->data, path, &b_written))
		{
			text_format(message, sizeof(message), "%s could not be written", EditorFileName(path));
			EditorTextImportSay(result->error, sizeof(result->error), LogVerbosity_Error, source_path, asset->line, message);
			return false;
		}
		result->written_count += b_written ? 1 : 0;
	}
	result->asset_count += import.count;
	LOG(LogEditor, Log, "%s read: %u of %s", source_path, import.count, asset_type_desc->name);

	// What there is to know.
	if(import.warning[0])
	{
		EditorTextImportSay(result->warning, sizeof(result->warning), LogVerbosity_Warning, source_path, import.warning_line, import.warning);
	}
	name_t left = NAME_NONE;
	u32 left_count = EditorTextImportCountOthers(shared_data, import.asset_type, source, &import, &left);
	if(left_count > 0)
	{
		text_format(message, sizeof(message), (left_count > 1) ? (char*)"it no longer has %s (and %u more): delete them if nobody uses them" :
		            (char*)"it no longer has %s: delete it if nobody uses it", EditorFileName(NameText(left)), left_count - 1);
		EditorTextImportSay(result->warning, sizeof(result->warning), LogVerbosity_Warning, source_path, 0, message);
	}
	return true;
}

/** Its place in the table, a new one if it was not there; 0 if it is full. */
internal_f editor_text_file_t*
EditorTextImportRemember(editor_text_import_t *text_import, name_t path)
{
	for(u32 idx = 0;
		idx < text_import->file_count;
		++idx)
	{
		if(NameEquals(text_import->files[idx].path, path))
		{
			return &text_import->files[idx];
		}
	}
	if(text_import->file_count == EDITOR_TEXT_IMPORT_FILES_MAX)
	{
		return 0;
	}
	editor_text_file_t *file = &text_import->files[text_import->file_count++];
	*file = { path, 0 };
	return file;
}

/** The texts of a class in this folder and in the ones inside it: the assets of each text go next to it. */
internal_f void
EditorTextImportFolder(editor_text_import_t *text_import, engine_shared_data_t *shared_data, asset_type_desc_t *asset_type_desc, char *folder,
                       editor_text_read_t *read, b32 b_changed_only, editor_text_import_result_t *result)
{
	SCRATCH_ARENA(&g_memory.transient);
	platform_directory_list_t list = {};
	if(!PlatformListDirectory(temp_arena, folder, &list))
	{
		return;
	}
	for(u32 idx = 0;
		idx < list.count;
		++idx)
	{
		char *name = list.entries[idx].name;
		if(cstr_size(folder) + cstr_size(name) + 2 > PLATFORM_MAX_PATH)
		{
			continue;
		}
		char path[PLATFORM_MAX_PATH];
		if(list.entries[idx].b_directory)
		{
			text_format(path, sizeof(path), "%s%s/", folder, name);
			EditorTextImportFolder(text_import, shared_data, asset_type_desc, path, read, b_changed_only, result);
			continue;
		}
		if(!AssetsHasExtension(name, asset_type_desc->text_extension))
		{
			continue;
		}
		text_format(path, sizeof(path), "%s%s", folder, name);

		// Its date before reading it: if it is written meanwhile, it is seen the next time.
		name_t source = NameFromText(SUBSYSTEM(shared_data, StringTable), path);
		editor_text_file_t *file = EditorTextImportRemember(text_import, source);
		u64 write_time = 0;
		PlatformFileWriteTime(path, &write_time);
		b32 b_changed = file && (file->write_time != write_time);
		if(file)
		{
			file->write_time = write_time;
		}

		// By itself, only one that is in use: a text that somebody is still writing waits for its first Import.
		name_t any = NAME_NONE;
		if(b_changed_only && (!b_changed || (EditorTextImportCountOthers(shared_data, asset_type_desc->asset_type, source, 0, &any) == 0)))
		{
			continue;
		}
		if(!EditorTextImportFile(shared_data, asset_type_desc, folder, source, read, result))
		{
			result->failed_count += 1;
		}
	}
}

/** The folders of a class with texts ("dialogs"), wherever they are in this one: "dialogs/", "examples/dialogs/". */
internal_f void
EditorTextImportFindFolders(editor_text_import_t *text_import, engine_shared_data_t *shared_data, asset_type_desc_t *asset_type_desc, char *folder,
                            editor_text_read_t *read, b32 b_changed_only, editor_text_import_result_t *result)
{
	SCRATCH_ARENA(&g_memory.transient);
	platform_directory_list_t list = {};
	if(!PlatformListDirectory(temp_arena, folder, &list))
	{
		return;
	}
	for(u32 idx = 0;
		idx < list.count;
		++idx)
	{
		char *name = list.entries[idx].name;
		char path[PLATFORM_MAX_PATH];
		if(!list.entries[idx].b_directory || (cstr_size(folder) + cstr_size(name) + 2 > PLATFORM_MAX_PATH))
		{
			continue;
		}
		text_format(path, sizeof(path), "%s%s/", folder, name);
		if(cstr_compare(name, asset_type_desc->text_folder))
		{
			EditorTextImportFolder(text_import, shared_data, asset_type_desc, path, read, b_changed_only, result);
		}
		else
		{
			EditorTextImportFindFolders(text_import, shared_data, asset_type_desc, path, read, b_changed_only, result);
		}
	}
}

global_f void
EditorTextImport(editor_text_import_t *text_import, engine_shared_data_t *shared_data, char *root, editor_text_read_t *read, b32 b_changed_only,
                 editor_text_import_result_t *result)
{
	*result = {};
	for(u32 type_idx = 0;
		type_idx < AssetTypeCount();
		++type_idx)
	{
		// The folders of each class that has texts.
		asset_type_desc_t *asset_type_desc = AssetTypeAt(type_idx);
		if(asset_type_desc->text_extension)
		{
			EditorTextImportFindFolders(text_import, shared_data, asset_type_desc, root, read, b_changed_only, result);
		}
	}
}

#endif // WITH_EDITOR
