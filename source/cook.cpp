/* date = December 23rd 2026 */

/* cook.h. */

#if WITH_EDITOR

/////////////
/// The pack being written

/** size bytes at the end of the pack. */
internal_f b32
CookWrite(cook_t *cook, void *data, u64 size)
{
	u64 done = 0;
	while(done < size)
	{
		u32 piece = (size - done > Megabyte(64)) ? (u32)Megabyte(64) : (u32)(size - done);
		if(!PlatformAppendFileWrite(&cook->file, (u8*)data + done, piece))
		{
			LOG(LogCook, Error, "The pack could not be written (disk full?)");
			return false;
		}
		done += piece;
	}
	cook->written += size;
	return true;
}

/** Zeros up to a multiple of 8: what comes next can be read where it is. */
internal_f b32
CookWriteAlign(cook_t *cook)
{
	u64 zero = 0;
	u64 rest = cook->written % 8;
	return (rest == 0) || CookWrite(cook, &zero, 8 - rest);
}

/** These bytes, as the file with this path. */
internal_f b32
CookAddBytes(cook_t *cook, char *path, buffer_t bytes)
{
	u32 path_size = cstr_size(path) + 1;
	if((cook->file_count == COOK_FILES_MAX) || (cook->paths_size + path_size > cook->paths_capacity))
	{
		LOG(LogCook, Error, "%s: more than %u files (COOK_FILES_MAX)", path, (u32)COOK_FILES_MAX);
		return false;
	}
	if(!CookWriteAlign(cook))
	{
		return false;
	}
	pack_file_t *file = &cook->files[cook->file_count++];
	file->offset = cook->written;
	file->size = bytes.size;
	file->path_offset = cook->paths_size;
	file->path_hash = ContentPathHash(path);
	bytes_copy(cook->paths + cook->paths_size, path, path_size);
	cook->paths_size += path_size;
	return CookWrite(cook, bytes.data, bytes.size);
}

/** A file of the disk as it is. Twice (two assets of one image), once. */
internal_f b32
CookAddFile(cook_t *cook, char *path)
{
	u32 hash = ContentPathHash(path);
	for(u32 idx = 0;
		idx < cook->file_count;
		++idx)
	{
		char *packed = cook->paths + cook->files[idx].path_offset;
		if((cook->files[idx].path_hash == hash) && (cstr_size(packed) == cstr_size(path)) && ContentPathStarts(packed, path, cstr_size(path)))
		{
			return true;
		}
	}
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t bytes = {};
	if(!PlatformReadFile(temp_arena, path, &bytes))
	{
		LOG(LogCook, Error, "%s could not be read", path);
		return false;
	}
	return CookAddBytes(cook, path, bytes);
}

/////////////
/// How each class is cooked

typedef b32 asset_cook_t(cook_t *cook, asset_t *asset);

struct asset_cook_desc_t
{
	u32 asset_type; // enum_asset_type
	asset_cook_t *cook;
};

/** An asset that reads badly stops the cook. */
internal_f b32
CookSayBroken(asset_t *asset, char *error)
{
	LOG(LogCook, Error, "%s is broken: %s", NameText(asset->path), error);
	return false;
}

internal_f b32
CookCopyFiles(cook_t *cook, asset_t *asset)
{
	return CookAddFile(cook, NameText(asset->path));
}

/** The .asset and the file it comes from (its .png, its .obj). */
internal_f b32
CookWithSource(cook_t *cook, asset_t *asset)
{
	name_t source = AssetFileSource(&asset->desc);
	if(NameIsNone(source))
	{
		return CookSayBroken(asset, (char*)"it does not say what it comes from");
	}
	return CookCopyFiles(cook, asset) && CookAddFile(cook, NameText(source));
}

internal_f b32
TextureCook(cook_t *cook, asset_t *asset)
{
	// The size of its image: enough to know that it is one.
	u32 width = 0;
	u32 height = 0;
	name_t source = AssetFileSource(&asset->desc);
	char *error = NameIsNone(source) ? 0 : ImagePNGSize(&g_memory.transient, NameText(source), &width, &height);
	return error ? CookSayBroken(asset, error) : CookWithSource(cook, asset);
}

internal_f b32
MeshCook(cook_t *cook, asset_t *asset)
{
	return CookWithSource(cook, asset);
}

internal_f b32
ActorCook(cook_t *cook, asset_t *asset)
{
	SCRATCH_ARENA(&g_memory.transient);
	char error[SERIALIZER_ERROR_MAX];
	level_actor_desc_t *actor = push_struct_zeroed(temp_arena, level_actor_desc_t);
	return ActorAssetLoad(cook->shared_data, NameText(asset->path), actor, error) ? CookCopyFiles(cook, asset) : CookSayBroken(asset, error);
}

internal_f b32
AnimationCook(cook_t *cook, asset_t *asset)
{
	SCRATCH_ARENA(&g_memory.transient);
	char error[SERIALIZER_ERROR_MAX];
	animation_t *animation = push_struct_zeroed(temp_arena, animation_t);
	return AnimationAssetLoad(cook->shared_data, NameText(asset->path), animation, error) ? CookCopyFiles(cook, asset) : CookSayBroken(asset, error);
}

internal_f b32
WidgetCook(cook_t *cook, asset_t *asset)
{
	SCRATCH_ARENA(&g_memory.transient);
	char error[SERIALIZER_ERROR_MAX];
	widget_asset_t *widget = push_struct_zeroed(temp_arena, widget_asset_t);
	return WidgetAssetLoad(cook->shared_data, NameText(asset->path), widget, error) ? CookCopyFiles(cook, asset) : CookSayBroken(asset, error);
}

internal_f b32
LevelCook(cook_t *cook, asset_t *asset)
{
	SCRATCH_ARENA(&g_memory.transient);
	char error[SERIALIZER_ERROR_MAX];
	level_desc_t *level = LevelDescCreate(temp_arena, CONFIG(cook->shared_data, Engine)->limits.max_actors);
	if(!level)
	{
		return false; // it says why
	}
	if(!LevelFileLoad(temp_arena, NameText(asset->path), cook->shared_data, level, error))
	{
		return CookSayBroken(asset, error);
	}
	if(level->missing_type_count > 0)
	{
		return CookSayBroken(asset, (char*)"the type of an actor could not be read");
	}

	// Its actors whole: the game reads one file and not all their types.
	serializer_writer_t writer = SerializerWriterBegin(temp_arena, LEVEL_FILE_MAX_SIZE);
	LevelFileWrite(&writer, level);
	return writer.b_error ? CookSayBroken(asset, (char*)"it is too big with its actors whole (LEVEL_FILE_MAX_SIZE)") :
	                        CookAddBytes(cook, NameText(asset->path), SerializerWriterResult(&writer));
}

/** Every Data Asset, of the engine or of the game: its struct is known by the reflection. */
internal_f b32
DataAssetCook(cook_t *cook, asset_t *asset)
{
	type_definition *type = ReflectionFindType(AssetTypeDesc(asset->type)->meta_type);
	SCRATCH_ARENA(&g_memory.transient);
	char error[SERIALIZER_ERROR_MAX];
	void *data = push_size_zeroed(temp_arena, type->size);
	if(!AssetFileLoadReflected(cook->shared_data, NameText(asset->path), asset->type, data, error))
	{
		return CookSayBroken(asset, error);
	}
	return CookCopyFiles(cook, asset);
}

// Without a row: DataAssetCook if it is a Data Asset, else CookCopyFiles.
static const asset_cook_desc_t k_asset_cooks[] =
{
	{ AssetType_Actor,     ActorCook     },
	{ AssetType_Mesh,      MeshCook      },
	{ AssetType_Texture,   TextureCook   },
	{ AssetType_Animation, AnimationCook },
	{ AssetType_Widget,    WidgetCook    },
	{ AssetType_Level,     LevelCook     },
};

internal_f asset_cook_t*
CookOfType(u32 asset_type)
{
	for(u32 idx = 0;
		idx < ArrayCount(k_asset_cooks);
		++idx)
	{
		if(k_asset_cooks[idx].asset_type == asset_type)
		{
			return k_asset_cooks[idx].cook;
		}
	}
	return AssetTypeIsDataAsset(asset_type) ? DataAssetCook : CookCopyFiles;
}

/////////////
/// What always goes: it is not an asset, nobody marks it

struct cook_always_t
{
	char *(*folder)();
	char *subfolder;
	char *ending;    // of the names of its files
	b32 b_required;  // without any there is no game
};

static const cook_always_t k_cook_always[] =
{
	{ AssetsDir,        "",       "engine.config", true  },
	{ AssetsDir,        "",       "game.config",   false },
	{ AssetsDir,        "",       "game.tags",     false },
	{ EngineContentDir, "",       ".ico",          false },
	{ EngineContentDir, "fonts/", ".ttf",          true  },
	{ EngineContentDir, "fonts/", ".txt",          false }, // their licences: they have to go with them
	// The shaders of this platform: its folder has only its own.
	{ ShadersDir,       "",       ".metal",        false },
	{ ShadersDir,       "",       ".metali",       false },
	{ ShadersDir,       "",       ".hlsl",         false },
	{ ShadersDir,       "",       ".hlsli",        false },
};

internal_f b32
CookAddAlways(cook_t *cook, cook_always_t *always)
{
	SCRATCH_ARENA(&g_memory.transient);
	char folder[PLATFORM_MAX_PATH];
	platform_directory_list_t list = {};
	if(!PathsJoin(folder, sizeof(folder), always->folder(), always->subfolder) || !PlatformListDirectory(temp_arena, folder, &list))
	{
		LOG(LogCook, Error, "%s%s could not be read", always->folder(), always->subfolder);
		return false;
	}
	u32 added = 0;
	u32 ending_length = cstr_size(always->ending);
	for(u32 idx = 0;
		idx < list.count;
		++idx)
	{
		char *name = list.entries[idx].name;
		u32 length = cstr_size(name);
		if(list.entries[idx].b_directory || (length < ending_length) || !cstr_compare(name + length - ending_length, always->ending))
		{
			continue;
		}
		char path[PLATFORM_MAX_PATH];
		if(!PathsJoin(path, sizeof(path), folder, name) || !CookAddFile(cook, path))
		{
			return false; // it says why
		}
		++added;
	}
	if(always->b_required && (added == 0))
	{
		LOG(LogCook, Error, "There is no %s in %s", always->ending, folder);
		return false;
	}
	return true;
}

/////////////
/// The cook

global_f u32
CookWarnMissing(engine_shared_data_t *shared_data, cook_settings_t *settings)
{
	asset_registry_t *asset_registry = SUBSYSTEM(shared_data, AssetRegistry);
	string_table_t *string_table = SUBSYSTEM(shared_data, StringTable);
	u32 missing = 0;
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		char *asset_path = NameText(asset_registry->assets[idx].path);
		SCRATCH_ARENA(&g_memory.transient);
		buffer_t text = {};
		if(!CookIsMarked(settings, asset_path) || !PlatformReadFile(temp_arena, asset_path, &text))
		{
			continue;
		}

		// Every text between quotes that is the path of an asset: whatever the class, without knowing its members.
		char *at = (char*)text.data;
		char *end = at + text.size;
		while(at < end)
		{
			if(*at != '"')
			{
				++at;
				continue;
			}
			char *begin = ++at;
			while((at < end) && (*at != '"') && (*at != '\n'))
			{
				++at;
			}
			char named[PLATFORM_MAX_PATH];
			u32 length = (u32)(at - begin);
			++at;
			if((length + 1 > sizeof(named)) || !ContentPathStarts(begin, AssetsDir(), cstr_size(AssetsDir())))
			{
				continue;
			}
			bytes_copy(named, begin, length);
			named[length] = 0;
			if(!AssetsHasExtension(named, (char*)ASSET_FILE_EXTENSION) && (AssetsTypeOfName(named) == AssetType_None))
			{
				continue;
			}
			if(!AssetRegistryFind(asset_registry, NameFromText(string_table, named)))
			{
				LOG(LogCook, Warning, "%s uses %s, which does not exist", asset_path, named);
				++missing;
			}
			else if(!CookIsMarked(settings, named))
			{
				LOG(LogCook, Warning, "%s uses %s, which is not marked: the game will not find it", asset_path, named);
				++missing;
			}
		}
	}
	return missing;
}

/** All the files, one after another. */
internal_f b32
CookWriteFiles(cook_t *cook)
{
	asset_registry_t *asset_registry = SUBSYSTEM(cook->shared_data, AssetRegistry);
	for(u32 idx = 0;
		idx < ArrayCount(k_cook_always);
		++idx)
	{
		if(!CookAddAlways(cook, (cook_always_t*)&k_cook_always[idx])) // k_ tables are the only const
		{
			return false;
		}
	}

	// Every one marked, each as its class says. All of them, to say every broken one at once.
	b32 b_ok = true;
	u32 cooked = 0;
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		asset_t *asset = &asset_registry->assets[idx];
		if(CookIsMarked(cook->settings, NameText(asset->path)))
		{
			b_ok = CookOfType(asset->type)(cook, asset) && b_ok;
			++cooked;
		}
	}
	LOG(LogCook, Log, "Assets cooked: %u of %u", cooked, asset_registry->count);
	return b_ok;
}

/** The rows, the paths and the footer: a pack is one only with it. */
internal_f b32
CookWriteEnd(cook_t *cook)
{
	pack_footer_t footer = {};
	footer.magic = PACK_MAGIC;
	footer.version = PACK_VERSION;
	footer.file_count = cook->file_count;
	footer.paths_size = cook->paths_size;
	if(!CookWriteAlign(cook))
	{
		return false;
	}
	footer.files_offset = cook->written;
	if(!CookWrite(cook, cook->files, (u64)cook->file_count * sizeof(pack_file_t)))
	{
		return false;
	}
	footer.paths_offset = cook->written;
	if(!CookWrite(cook, cook->paths, cook->paths_size) || !CookWriteAlign(cook))
	{
		return false;
	}
	footer.pack_size = cook->written + sizeof(footer);
	return CookWrite(cook, &footer, sizeof(footer));
}

global_f b32
CookRun(engine_shared_data_t *shared_data, cook_settings_t *settings, char *path)
{
	// A level that does not exist: the game would open to nothing.
	if(NameIsNone(settings->start_level) || !AssetRegistryFind(SUBSYSTEM(shared_data, AssetRegistry), settings->start_level))
	{
		LOG(LogCook, Error, "The first level does not exist: %s (game.start_level, in the settings)",
		    NameIsNone(settings->start_level) ? (char*)"none" : NameText(settings->start_level));
		return false;
	}
	if(SUBSYSTEM(shared_data, AssetRegistry)->broken_count > 0)
	{
		LOG(LogCook, Error, "There are %u assets that cannot be read (above): nothing is cooked", SUBSYSTEM(shared_data, AssetRegistry)->broken_count);
		return false;
	}
	u32 missing = CookWarnMissing(shared_data, settings);
	if(missing > 0)
	{
		LOG(LogCook, Warning, "Assets named and not in the cook: %u (above)", missing);
	}

	// Next to it, with another name until it is whole.
	char temp_path[PLATFORM_MAX_PATH];
	if(cstr_size(path) + 5 > sizeof(temp_path))
	{
		LOG(LogCook, Error, "The pack's path is too long: %s", path);
		return false;
	}
	text_format(temp_path, sizeof(temp_path), "%s.tmp", path);

	SCRATCH_ARENA(&g_memory.transient);
	cook_t cook = {};
	cook.shared_data = shared_data;
	cook.settings = settings;
	cook.files = push_array(temp_arena, COOK_FILES_MAX, pack_file_t);
	cook.paths_capacity = COOK_FILES_MAX * 128;
	cook.paths = (char*)push_size(temp_arena, cook.paths_capacity);
	if(!PlatformAppendFileOpen(temp_path, &cook.file))
	{
		LOG(LogCook, Error, "%s could not be opened to write", temp_path);
		return false;
	}
	b32 b_ok = CookWriteFiles(&cook) && CookWriteEnd(&cook);
	PlatformAppendFileClose(&cook.file);
	if(!b_ok || !PlatformRenameFile(temp_path, path))
	{
		LOG(LogCook, Error, "NOT cooked");
		PlatformDeleteFile(temp_path);
		return false;
	}
	LOG(LogCook, Log, "Cooked: %s, %u files, %u KB", path, cook.file_count, (u32)(cook.written / 1024));
	return true;
}

/////////////
/// Who the program is: its name and its icon

/** The image at this size (a square), its colors averaged; a small one keeps its pixels. One that is not a square goes in the middle. */
internal_f void
CookScaleIcon(image_t *image, image_t *out)
{
	u32 side = (image->width > image->height) ? image->width : image->height;
	s32 left = (s32)(side - image->width) / 2;
	s32 top = (s32)(side - image->height) / 2;
	for(u32 y = 0;
		y < out->height;
		++y)
	{
		for(u32 x = 0;
			x < out->width;
			++x)
		{
			// The pixels of the image under this one: at least one.
			u32 x0 = x * side / out->width;
			u32 y0 = y * side / out->height;
			u32 x1 = (x + 1) * side / out->width;
			u32 y1 = (y + 1) * side / out->height;
			x1 = (x1 > x0) ? x1 : (x0 + 1);
			y1 = (y1 > y0) ? y1 : (y0 + 1);

			// What is seen through counts less: its color is not anybody's.
			u64 color[3] = {};
			u64 alpha = 0;
			for(u32 from_y = y0;
				from_y < y1;
				++from_y)
			{
				for(u32 from_x = x0;
					from_x < x1;
					++from_x)
				{
					s32 at_x = (s32)from_x - left;
					s32 at_y = (s32)from_y - top;
					if((at_x < 0) || (at_y < 0) || (at_x >= (s32)image->width) || (at_y >= (s32)image->height))
					{
						continue;
					}
					u8 *pixel = image->pixels + ((u64)at_y * image->width + at_x) * 4;
					color[0] += (u64)pixel[0] * pixel[3];
					color[1] += (u64)pixel[1] * pixel[3];
					color[2] += (u64)pixel[2] * pixel[3];
					alpha += pixel[3];
				}
			}
			u8 *to = out->pixels + ((u64)y * out->width + x) * 4;
			to[0] = (u8)(alpha ? (color[0] / alpha) : 0);
			to[1] = (u8)(alpha ? (color[1] / alpha) : 0);
			to[2] = (u8)(alpha ? (color[2] / alpha) : 0);
			to[3] = (u8)(alpha / ((u64)(x1 - x0) * (y1 - y0)));
		}
	}
}

/** An .ico: its header, a row per size and each one as a PNG (Windows Vista and later, and macOS, read them). */
internal_f b32
CookWriteIcon(image_t *image, char *path)
{
	static const u32 k_sizes[] = { 256, 128, 64, 48, 32, 16 };
	SCRATCH_ARENA(&g_memory.transient);
	u32 header_size = 6 + 16 * ArrayCount(k_sizes);
	u8 *pngs[ArrayCount(k_sizes)] = {};
	u64 sizes[ArrayCount(k_sizes)] = {};
	u64 total = header_size;
	for(u32 idx = 0;
		idx < ArrayCount(k_sizes);
		++idx)
	{
		image_t scaled = {};
		scaled.width = k_sizes[idx];
		scaled.height = k_sizes[idx];
		scaled.pixels = (u8*)push_size(temp_arena, scaled.width * scaled.height * 4);
		CookScaleIcon(image, &scaled);
		pngs[idx] = ImageEncodePNG(temp_arena, &scaled, &sizes[idx]);
		if(!pngs[idx])
		{
			return false;
		}
		total += sizes[idx];
	}

	u8 *file = (u8*)push_size(temp_arena, (u32)total);
	bytes_set(file, 0, header_size);
	file[2] = 1; // an icon
	file[4] = (u8)(ArrayCount(k_sizes));
	u32 at = header_size;
	for(u32 idx = 0;
		idx < ArrayCount(k_sizes);
		++idx)
	{
		u8 *row = file + 6 + 16 * idx;
		row[0] = (u8)k_sizes[idx]; // 256 is written 0
		row[1] = (u8)k_sizes[idx];
		row[4] = 1;  // planes
		row[6] = 32; // bits of a pixel
		u32 size = (u32)sizes[idx];
		bytes_copy(row + 8, &size, 4);
		bytes_copy(row + 12, &at, 4);
		bytes_copy(file + at, pngs[idx], size);
		at += size;
	}
	return PlatformWriteFile(path, file, total);
}

global_f b32
CookWriteExecutable(engine_shared_data_t *shared_data, cook_settings_t *settings, char *project_name, char *pack_path)
{
	// Next to the pack.
	char folder[PLATFORM_MAX_PATH];
	char name_path[PLATFORM_MAX_PATH];
	char icon_path[PLATFORM_MAX_PATH];
	u32 length = cstr_size(pack_path);
	while((length > 0) && (pack_path[length - 1] != '/') && (pack_path[length - 1] != '\\'))
	{
		--length;
	}
	text_format(folder, sizeof(folder), "%.*s", (s32)length, pack_path);
	if(!PathsJoin(name_path, sizeof(name_path), folder, (char*)COOK_NAME_FILE) || !PathsJoin(icon_path, sizeof(icon_path), folder, (char*)COOK_ICON_FILE))
	{
		return false;
	}

	char *name = NameIsNone(settings->executable.name) ? project_name : NameText(settings->executable.name);
	char *error = CookExecutableNameError(name);
	if(error)
	{
		LOG(LogCook, Error, "The program cannot be called \"%s\": %s (Settings > Cook)", name, error);
		return false;
	}
	b32 b_ok = PlatformWriteFile(name_path, name, cstr_size(name));

	// Its icon: the one of the engine as it is, or the texture's image.
	if(NameIsNone(settings->executable.icon.path))
	{
		char engine_icon[PLATFORM_MAX_PATH];
		b_ok = b_ok && PathsJoin(engine_icon, sizeof(engine_icon), EngineContentDir(), (char*)"engine.ico") && PlatformCopyFile(engine_icon, icon_path);
	}
	else
	{
		SCRATCH_ARENA(&g_memory.transient);
		asset_registry_t *asset_registry = SUBSYSTEM(shared_data, AssetRegistry);
		image_t image = {};
		asset_t *asset = AssetRegistryIsOfType(asset_registry, settings->executable.icon, AssetType_Texture) ?
		                 AssetRegistryFind(asset_registry, settings->executable.icon.path) : 0;
		error = asset ? ImageReadPNG(temp_arena, NameText(AssetFileSource(&asset->desc)), &image) : (char*)"it is not a texture of the project";
		if(error)
		{
			LOG(LogCook, Error, "The icon %s cannot be used: %s (Settings > Cook)", NameText(settings->executable.icon.path), error);
			return false;
		}
		b_ok = b_ok && CookWriteIcon(&image, icon_path);
	}
	if(!b_ok)
	{
		LOG(LogCook, Error, "The name and the icon of the program could not be written in %s", folder);
	}
	return b_ok;
}

global_f int
CookMain(engine_t *engine, char *path)
{
	// What a tool has, without its window: the assets, the game's classes and the configuration.
	PlatformInit();
	ComponentTypesInit();
	memory_sandbox_desc_t sandboxes[enum_memory_sandbox_num];
	ConfigSandboxes(engine->config, sandboxes);
	if(!EngineMemoryInit(&g_memory.permanent, sandboxes) || !SubsystemCollectionInit(&engine->shared_data, true, engine->config))
	{
		return EngineExitCode_CookFailed;
	}
	char library[PLATFORM_MAX_PATH];
	if(!ProjectLibraryPath(engine->project, library, sizeof(library)) ||
	   !GameModuleReadTypes(SUBSYSTEM(&engine->shared_data, GameModule), library))
	{
		return EngineExitCode_GameLoadFailed;
	}
	EngineScanAssets(engine);

	char settings_path[PLATFORM_MAX_PATH];
	char error[SERIALIZER_ERROR_MAX];
	cook_settings_t *settings = push_struct_zeroed(&g_memory.permanent, cook_settings_t);
	PathsJoin(settings_path, sizeof(settings_path), AssetsDir(), (char*)COOK_SETTINGS_FILE);
	if(!CookSettingsLoad(settings, &engine->shared_data, settings_path, error))
	{
		LOG(LogCook, Error, "%s: %s", settings_path, error);
		return EngineExitCode_CookFailed;
	}
	if(!CookWriteExecutable(&engine->shared_data, settings, NameText(engine->project->file.name), path))
	{
		return EngineExitCode_CookFailed;
	}
	return CookRun(&engine->shared_data, settings, path) ? EngineExitCode_Ok : EngineExitCode_CookFailed;
}

#endif // WITH_EDITOR
