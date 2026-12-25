/* date = December 23rd 2026 */

/* cook_settings.h. */

#if WITH_EDITOR

#define COOK_SETTINGS_VERSION 1

internal_f b32
CookPathIsFolder(char *path)
{
	u32 length = cstr_size(path);
	return (length > 0) && (path[length - 1] == '/');
}

/** How many rules there are. */
internal_f u32
CookCountRules(cook_settings_t *settings)
{
	u32 count = 0;
	while((count < ArrayCount(settings->rules)) && !NameIsNone(settings->rules[count].path))
	{
		++count;
	}
	return count;
}

global_f char*
CookExecutableNameError(char *name)
{
	u32 length = cstr_size(name);
	if(length == 0)
	{
		return (char*)"it needs a name";
	}
	if((name[0] == '.') || (name[0] == ' ') || (name[length - 1] == '.') || (name[length - 1] == ' '))
	{
		return (char*)"it cannot start or end with a dot or a space";
	}

	// What Windows does not let in a file, and '%', that its scripts would take as theirs.
	char *refused = (char*)"/\\:*?\"<>|%";
	for(char *at = name;
		*at;
		++at)
	{
		for(char *other = refused;
			*other;
			++other)
		{
			if((*at == *other) || ((u8)*at < ' '))
			{
				return (char*)"it cannot have / \\ : * ? \" < > | nor %";
			}
		}
	}
	return 0;
}

global_f b32
CookIsMarked(cook_settings_t *settings, char *path)
{
	if(!NameIsNone(settings->start_level) && cstr_compare(NameText(settings->start_level), path))
	{
		return true;
	}

	// The longest rule it is under: the most precise one.
	b32 b_cooked = false;
	u32 best_length = 0;
	u32 path_length = cstr_size(path);
	u32 count = CookCountRules(settings);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		char *rule = NameText(settings->rules[idx].path);
		u32 length = cstr_size(rule);
		b32 b_applies = ContentPathStarts(path, rule, length) && (CookPathIsFolder(rule) || (length == path_length));
		if(b_applies && (length > best_length))
		{
			best_length = length;
			b_cooked = settings->rules[idx].b_cooked;
		}
	}
	return b_cooked;
}

global_f b32
CookMark(cook_settings_t *settings, name_t path, b32 b_cooked)
{
	// The rules it replaces: its own and, of a folder, the ones of what it has.
	SCRATCH_ARENA(&g_memory.transient);
	cook_settings_t *next = push_struct_zeroed(temp_arena, cook_settings_t);
	next->start_level = settings->start_level;
	next->executable = settings->executable;
	char *text = NameText(path);
	u32 length = cstr_size(text);
	b32 b_folder = CookPathIsFolder(text);
	u32 kept = 0;
	u32 count = CookCountRules(settings);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		char *rule = NameText(settings->rules[idx].path);
		b32 b_replaced = ContentPathStarts(rule, text, length) && (b_folder || (rule[length] == 0));
		if(!b_replaced)
		{
			next->rules[kept++] = settings->rules[idx];
		}
	}

	// One of its own only if what it is under says otherwise.
	name_t start_level = next->start_level;
	next->start_level = NAME_NONE; // it is always in: here only the rules count
	b32 b_already = (CookIsMarked(next, text) != 0) == (b_cooked != 0);
	next->start_level = start_level;
	if(!b_already)
	{
		if(kept == ArrayCount(next->rules))
		{
			LOG(LogEditor, Error, "No room for another rule in the cook (COOK_RULES_MAX): %s stays as it was", text);
			return false;
		}
		next->rules[kept].path = path;
		next->rules[kept].b_cooked = (b_cooked != 0);
	}
	*settings = *next;
	return true;
}

/** The first time: everything, but the assets that are only for the tests. */
internal_f void
CookSettingsDefault(cook_settings_t *settings, engine_shared_data_t *shared_data)
{
	asset_registry_t *asset_registry = SUBSYSTEM(shared_data, AssetRegistry);
	CookMark(settings, NameFromText(SUBSYSTEM(shared_data, StringTable), AssetsDir()), true);
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		if(ContentPathStarts(asset_registry->assets[idx].name, (char*)"test_", 5))
		{
			CookMark(settings, asset_registry->assets[idx].path, false);
		}
	}
}

global_f b32
CookSettingsLoad(cook_settings_t *settings, engine_shared_data_t *shared_data, char *path, char *error)
{
	*settings = {};
	error[0] = 0;
	string_table_t *string_table = SUBSYSTEM(shared_data, StringTable);

	// The first level, as the engine will look for it.
	char start_level[PLATFORM_MAX_PATH];
	if(ConfigStartLevelPath(SUBSYSTEM(shared_data, Config), start_level, sizeof(start_level)))
	{
		settings->start_level = NameFromText(string_table, start_level);
	}

	if(!PlatformFileExists(path))
	{
		CookSettingsDefault(settings, shared_data);
		return true;
	}

	SCRATCH_ARENA(&g_memory.transient);
	buffer_t text = {};
	if(!SerializerDiskRead(temp_arena, path, &text))
	{
		SerializerCopyError(error, (char*)"it could not be read");
		return false;
	}
	serializer_reader_t reader = SerializerReaderBegin(text, string_table);
	u32 version = 0;
	b32 b_read = SerializerReadExpectedKey(&reader, (char*)"version") && SerializerReadValue(&reader, MetaType_u32, &version) &&
	             (version == COOK_SETTINGS_VERSION) && SerializerReadExpectedKey(&reader, (char*)"cook") &&
	             SerializerReadValue(&reader, MetaType_cook_settings_t, settings);
	if(!b_read || reader.b_error)
	{
		SerializerCopyError(error, reader.b_error ? reader.error : (char*)"it is of another version");
		name_t first = settings->start_level;
		*settings = {};
		settings->start_level = first;
		return false;
	}
	return true;
}

global_f b32
CookSettingsSave(cook_settings_t *settings, char *path)
{
	SCRATCH_ARENA(&g_memory.transient);
	serializer_writer_t writer = SerializerWriterBegin(temp_arena, Kilobyte(128));
	u32 version = COOK_SETTINGS_VERSION;
	SerializerWriteValue(&writer, (char*)"version", MetaType_u32, &version);
	SerializerWriteBlockBegin(&writer, (char*)"cook", 0);
	SerializerWriteMembers(&writer, MetaType_cook_settings_t, settings);
	SerializerWriteBlockEnd(&writer);
	return !writer.b_error && SerializerDiskWrite(path, SerializerWriterResult(&writer));
}

global_f b32
CookContentFilter(void *user, char *path)
{
	b32 b_asset = AssetsHasExtension(path, (char*)ASSET_FILE_EXTENSION) || (AssetsTypeOfName(path) != AssetType_None);
	return !b_asset || CookIsMarked((cook_settings_t*)user, path);
}

#endif // WITH_EDITOR
