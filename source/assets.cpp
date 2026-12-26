/* date = December 18th 2026 */

static const asset_type_desc_t k_asset_types[] =
{
	{ AssetType_None,       ClassKind_None,  "None",         0,        0,      0,            MetaType_none,            0,                      0                         },
	{ AssetType_Actor,      ClassKind_Asset, "Actor types",  0,        0,      "Actor",      MetaType_none,            0,                      0                         }, // an actor's block
	{ AssetType_Mesh,       ClassKind_Asset, "Meshes",       0,        ".obj", "Mesh",       MetaType_mesh_asset_t,    MeshAssetRelease,       MeshAssetUnloadUnused     },
	{ AssetType_Texture,    ClassKind_Asset, "Textures",     0,        ".png", "Texture",    MetaType_texture_asset_t, TextureAssetRelease,    TextureAssetUnloadUnused  },
	{ AssetType_AddonShape, ClassKind_Asset, "Addon shapes", 0,        0,      "AddonShape", MetaType_none,            AddonShapeAssetRelease, AddonShapeAssetUnloadUnused }, // its strokes
	{ AssetType_Animation,  ClassKind_Asset, "Animations",   0,        0,      "Animation",  MetaType_none,            AnimationAssetRelease,  AnimationAssetUnloadUnused }, // its states
	{ AssetType_Widget,     ClassKind_Asset, "Widgets",      0,        0,      "Widget",     MetaType_none,            WidgetAssetRelease,     WidgetAssetUnloadUnused }, // its elements
	{ AssetType_Level,      ClassKind_Asset, "Levels",       ".level", 0,      0,            MetaType_none,            0,                      0                         },
	{ AssetType_Blueprint,  ClassKind_DataAsset, "Blueprints", 0,      0,      "Blueprint",  MetaType_blueprint_asset_t, 0,                    0                         },
	{ AssetType_InputAction, ClassKind_DataAsset, "Input actions", 0,  0,      "InputAction", MetaType_input_action_asset_t, 0,                 0                         },
	{ AssetType_ActionSet,  ClassKind_DataAsset, "Action sets", 0,     0,      "ActionSet",  MetaType_action_set_asset_t, 0,                   0                         },
	{ AssetType_GameMode,   ClassKind_DataAsset, "Game modes", 0,      0,      "GameMode",   MetaType_game_mode_asset_t, 0,                    0                         },
	{ AssetType_CameraEffect, ClassKind_DataAsset, "Camera effects", 0, 0,     "CameraEffect", MetaType_camera_effect_t, 0,                    0                         },
	{ AssetType_WidgetAnimation, ClassKind_DataAsset, "Widget animations", 0, 0, "WidgetAnimation", MetaType_widget_animation_t, 0,             0                         },
};
static_assert((ArrayCount(k_asset_types)) == AssetType_Num, "k_asset_types needs one entry per enum_asset_type");

/** Folders under the root that are not the project's assets (the editor's and the engine's own fonts, and what was deleted: asset_files.h). */
static const char *k_assets_skipped_folders[] =
{
	"editor",
	"engine",
	".trash",
};

/* The added classes (a module's, in its memory): rows in number order, from GAME_TYPE_FIRST. */
struct asset_types_added_t
{
	asset_type_desc_t *rows;
	u32 count;
};

global asset_types_added_t g_asset_types_added;

global_f asset_type_desc_t*
AssetTypeDesc(u32 type)
{
	// The engine's own, by number (the table is const: the one cast of this file).
	if(type < AssetType_Num)
	{
		return (asset_type_desc_t*)&k_asset_types[type];
	}

	// An added one.
	for(u32 idx = 0;
		idx < g_asset_types_added.count;
		++idx)
	{
		if(g_asset_types_added.rows[idx].asset_type == type)
		{
			return &g_asset_types_added.rows[idx];
		}
	}
	return 0;
}

global_f b32
AssetTypeIsDataAsset(u32 type)
{
	asset_type_desc_t *desc = AssetTypeDesc(type);
	return desc && (desc->kind == ClassKind_DataAsset);
}

global_f u32
AssetTypeCount()
{
	return (AssetType_Num - 1) + g_asset_types_added.count;
}

global_f asset_type_desc_t*
AssetTypeAt(u32 idx)
{
	// The engine's first (without None), then the added ones.
	u32 engine_count = AssetType_Num - 1;
	if(idx < engine_count)
	{
		return AssetTypeDesc(AssetType_None + 1 + idx);
	}
	u32 added = idx - engine_count;
	return (added < g_asset_types_added.count) ? &g_asset_types_added.rows[added] : 0;
}

global_f void
AssetTypesAdd(asset_type_desc_t *rows, u32 count)
{
	// Their numbers, never the engine's: whoever adds them checked them (a mistake here is the engine's).
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		MAYORANA_ASSERT((rows[idx].asset_type >= GAME_TYPE_FIRST) && (rows[idx].asset_type < GAME_TYPE_FIRST + GAME_TYPES_MAX));
	}
	g_asset_types_added.rows = rows;
	g_asset_types_added.count = count;
}

global_f void
AssetTypesRemoveAdded()
{
	g_asset_types_added = {};
}

global_f b32
AssetRegistryInit(asset_registry_t *asset_registry, arena_t *memory, engine_shared_data_t *shared_data)
{
	asset_registry->count = 0;
	asset_registry->capacity = ASSETS_MAX;
	asset_registry->b_full = false;
	return true;
}

internal_f char
AssetsLower(char c)
{
	if((c >= 'A') && (c <= 'Z'))
	{
		return (char)(c - 'A' + 'a');
	}
	return c;
}

/** True if name ends in extension (without case) and is more than just that. */
internal_f b32
AssetsHasExtension(char *name, char *extension)
{
	u32 name_length = cstr_size(name);
	u32 extension_length = cstr_size(extension);
	if(name_length <= extension_length)
	{
		return false;
	}
	char *end = name + name_length - extension_length;
	for(u32 idx = 0;
		idx < extension_length;
		++idx)
	{
		if(AssetsLower(end[idx]) != extension[idx])
		{
			return false;
		}
	}
	return true;
}

/** The asset type of a file name by its extension, AssetType_None if it is not an asset. */
internal_f u32
AssetsTypeOfName(char *name)
{
	for(u32 type = AssetType_None + 1;
		type < AssetType_Num;
		++type)
	{
		char *extension = k_asset_types[type].extension;
		if(extension && AssetsHasExtension(name, extension))
		{
			return type;
		}
	}
	return AssetType_None;
}

/** a before b: by type, then by path (byte order). */
internal_f b32
AssetsLess(asset_t *a, asset_t *b)
{
	if(a->type != b->type)
	{
		return a->type < b->type;
	}
	char *pa = NameText(a->path);
	char *pb = NameText(b->path);
	while(*pa && (*pa == *pb))
	{
		++pa;
		++pb;
	}
	return (u8)*pa < (u8)*pb;
}

/** dest = "<folder>/<name>". False if it does not fit. */
internal_f b32
AssetsJoinPath(char *dest, char *folder, char *name)
{
	// PathsJoin without its log: the caller says what was left out. A folder ending in '/' (AssetsDir()) gets no other, so
	// the paths are written as the components keep them ("../data/textures/crate.asset").
	u32 folder_length = cstr_size(folder);
	u32 name_length = cstr_size(name);
	u32 separator = ((folder_length > 0) && (folder[folder_length - 1] != '/')) ? 1 : 0;
	if(folder_length + separator + name_length + 1 > PLATFORM_MAX_PATH)
	{
		return false;
	}
	bytes_copy(dest, folder, folder_length);
	if(separator)
	{
		dest[folder_length] = '/';
	}
	bytes_copy(dest + folder_length + separator, name, name_length + 1);
	return true;
}

internal_f b32
AssetsIsSkippedFolder(char *name, u32 depth)
{
	if(depth != 0)
	{
		return false; // the skipped folders are the root's
	}
	for(u32 idx = 0;
		idx < ArrayCount(k_assets_skipped_folders);
		++idx)
	{
		if(cstr_compare((char*)k_assets_skipped_folders[idx], name))
		{
			return true;
		}
	}
	return false;
}

/** One folder and, below it, its folders. False if the registry filled up. */
internal_f b32
AssetsScanFolder(asset_registry_t *asset_registry, char *folder, u32 depth, engine_shared_data_t *shared_data)
{
	// The listing only lives while this folder is scanned (its sub folders use the temporary memory after it).
	SCRATCH_ARENA(&g_memory.transient);
	platform_directory_list_t list = {};
	if(!ContentListDirectory(temp_arena, folder, &list))
	{
		return true; // a folder that cannot be read is left out, the rest goes on
	}

	b32 b_ok = true;
	for(u32 idx = 0;
		(idx < list.count) && b_ok;
		++idx)
	{
		platform_directory_entry_t *entry = &list.entries[idx];
		char path[PLATFORM_MAX_PATH];
		if(!AssetsJoinPath(path, folder, entry->name))
		{
			LOG(LogAssetRegistry, Warning, "Path too long, left out: %s/%s", folder, entry->name);
			continue;
		}

		if(entry->b_directory)
		{
			if(!AssetsIsSkippedFolder(entry->name, depth))
			{
				b_ok = AssetsScanFolder(asset_registry, path, depth + 1, shared_data);
			}
			continue;
		}

		asset_desc_t desc = {};
		u32 type = AssetsTypeOfName(entry->name);
		if(AssetsHasExtension(entry->name, ASSET_FILE_EXTENSION))
		{
			// Its type is inside. A broken one is left out, the rest goes on.
			char error[SERIALIZER_ERROR_MAX];
			if(!AssetFileLoad(shared_data, path, &desc, error))
			{
				LOG(LogAssetRegistry, Error, "%s left out: %s", path, error);
				++asset_registry->broken_count;
				continue;
			}
			type = desc.type;
		}
		if(type == AssetType_None)
		{
			continue;
		}
		if(asset_registry->count >= asset_registry->capacity)
		{
			LOG(LogAssetRegistry, Warning, "More than %u assets, the rest are left out (ASSETS_MAX)", asset_registry->capacity);
			asset_registry->b_full = true;
			b_ok = false;
			break;
		}

		asset_t *asset = &asset_registry->assets[asset_registry->count++];
		asset->type = type;
		asset->desc = desc;
		asset->path = NameFromText(SUBSYSTEM(shared_data, StringTable), path);
		char *text = NameText(asset->path);
		// Its name, after the last '/': the folder may end in one or not.
		asset->name = text;
		for(char *at = text;
			*at;
			++at)
		{
			if(*at == '/')
			{
				asset->name = at + 1;
			}
		}
	}

	return b_ok;
}

global_f b32
AssetRegistryScan(asset_registry_t *asset_registry, char *root, engine_shared_data_t *shared_data)
{
	asset_registry->count = 0;
	asset_registry->broken_count = 0;
	asset_registry->b_full = false;

	b32 b_root_exists = false;
	{
		SCRATCH_ARENA(&g_memory.transient);
		platform_directory_list_t probe = {};
		b_root_exists = ContentListDirectory(temp_arena, root, &probe);
	}
	if(!b_root_exists)
	{
		LOG(LogAssetRegistry, Error, "Cannot read the assets folder %s", root);
		return false;
	}

	b32 b_ok = AssetsScanFolder(asset_registry, root, 0, shared_data);

	// Insertion sort: a few hundred assets, once per scan.
	for(u32 idx = 1;
		idx < asset_registry->count;
		++idx)
	{
		asset_t moving = asset_registry->assets[idx];
		u32 at = idx;
		while((at > 0) && AssetsLess(&moving, &asset_registry->assets[at - 1]))
		{
			asset_registry->assets[at] = asset_registry->assets[at - 1];
			--at;
		}
		asset_registry->assets[at] = moving;
	}
	return b_ok;
}

global_f asset_t*
AssetRegistryFind(asset_registry_t *asset_registry, name_t path)
{
	if(NameIsNone(path))
	{
		return 0;
	}
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		if(NameEquals(asset_registry->assets[idx].path, path))
		{
			return &asset_registry->assets[idx];
		}
	}
	return 0;
}

/** This file name without its extension is name. */
internal_f b32
AssetsFileIsNamed(char *file_name, char *name)
{
	u32 length = cstr_size(name);
	u32 file_length = cstr_size(file_name);
	if((length == 0) || (length >= file_length) || (file_name[length] != '.'))
	{
		return false;
	}
	for(u32 idx = 0;
		idx < length;
		++idx)
	{
		if(file_name[idx] != name[idx])
		{
			return false;
		}
	}
	// What is left is the extension, not more of the name ("city" is not "city.old.level").
	for(u32 idx = length + 1;
		idx < file_length;
		++idx)
	{
		if(file_name[idx] == '.')
		{
			return false;
		}
	}
	return true;
}

global_f asset_t*
AssetRegistryFindByName(asset_registry_t *asset_registry, u32 type, char *name)
{
	asset_t *found = 0;
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		asset_t *asset = &asset_registry->assets[idx];
		if((asset->type != type) || !AssetsFileIsNamed(asset->name, name))
		{
			continue;
		}
		if(found)
		{
			LOG(LogAssetRegistry, Warning, "Two assets are called %s: %s is used, not %s", name, NameText(found->path), NameText(asset->path));
			break;
		}
		found = asset;
	}
	return found;
}

/** The type that is imported from this file, by its extension; AssetType_None if none is. */
internal_f u32
AssetsTypeOfSource(char *name)
{
	for(u32 type = AssetType_None + 1;
		type < AssetType_Num;
		++type)
	{
		char *extension = k_asset_types[type].source_extension;
		if(extension && AssetsHasExtension(name, extension))
		{
			return type;
		}
	}
	return AssetType_None;
}

/** dest = source_path without its extension + "_" + suffix (0 = none) + ".asset". False if it does not fit. */
internal_f b32
AssetsMakeAssetPath(char *dest, char *source_path, char *source_extension, char *suffix)
{
	u32 base_length = cstr_size(source_path) - cstr_size(source_extension);
	u32 suffix_length = suffix ? cstr_size(suffix) + 1 : 0; // with the '_'
	u32 extension_length = cstr_size(ASSET_FILE_EXTENSION);
	if(base_length + suffix_length + extension_length + 1 > PLATFORM_MAX_PATH)
	{
		return false;
	}
	bytes_copy(dest, source_path, base_length);
	if(suffix)
	{
		dest[base_length] = '_';
		bytes_copy(dest + base_length + 1, suffix, suffix_length - 1);
	}
	bytes_copy(dest + base_length + suffix_length, (void*)ASSET_FILE_EXTENSION, extension_length + 1);
	return true;
}

/** One file: writes its .asset if no asset comes from it yet. True if it wrote one. */
internal_f b32
AssetsImportFile(asset_registry_t *asset_registry, char *path, u32 type, engine_shared_data_t *shared_data)
{
	name_t source = NameFromText(SUBSYSTEM(shared_data, StringTable), path);
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		if(NameEquals(AssetFileSource(&asset_registry->assets[idx].desc), source))
		{
			return false; // already imported, whatever its asset is called
		}
	}

	asset_type_desc_t *type_desc = AssetTypeDesc(type);
	char asset_path[PLATFORM_MAX_PATH];
	if(!AssetsMakeAssetPath(asset_path, path, type_desc->source_extension, 0))
	{
		LOG(LogAssetRegistry, Warning, "Path too long, not imported: %s", path);
		return false;
	}
	if(PlatformFileExists(asset_path))
	{
		// Another asset has the name (a mesh and its texture, crate.obj and crate.png): this one says its type. If it is
		// not in the registry it is a broken file, maybe this one's: it is fixed by hand, not duplicated.
		b32 b_other_asset = AssetRegistryFind(asset_registry, NameFromText(SUBSYSTEM(shared_data, StringTable), asset_path)) != 0;
		if(!b_other_asset ||
		   !AssetsMakeAssetPath(asset_path, path, type_desc->source_extension, type_desc->file_name) ||
		   PlatformFileExists(asset_path))
		{
			LOG(LogAssetRegistry, Warning, "%s not imported, %s is already there", path, asset_path);
			return false;
		}
	}

	asset_desc_t asset = {};
	asset.type = type;
	AssetFileSetSource(&asset, source);
	if(!AssetFileSave(asset_path, &asset))
	{
		LOG(LogAssetRegistry, Error, "Could NOT write %s", asset_path);
		return false;
	}
	LOG(LogAssetRegistry, Log, "Imported %s as %s", path, asset_path);

	// In the registry from now on (at the end, the scan after the import sorts it): the next file may want its name.
	if(asset_registry->count < asset_registry->capacity)
	{
		asset_t *added = &asset_registry->assets[asset_registry->count++];
		*added = {};
		added->type = type;
		added->path = NameFromText(SUBSYSTEM(shared_data, StringTable), asset_path);
		added->name = NameText(added->path);
		added->desc = asset;
	}
	return true;
}

/** One folder and, below it, its folders. Returns how many .asset files it wrote. */
internal_f u32
AssetsImportFolder(asset_registry_t *asset_registry, char *folder, u32 depth, engine_shared_data_t *shared_data)
{
	SCRATCH_ARENA(&g_memory.transient);
	platform_directory_list_t list = {};
	if(!PlatformListDirectory(temp_arena, folder, &list))
	{
		return 0;
	}

	u32 imported = 0;
	for(u32 idx = 0;
		idx < list.count;
		++idx)
	{
		platform_directory_entry_t *entry = &list.entries[idx];
		char path[PLATFORM_MAX_PATH];
		if(!AssetsJoinPath(path, folder, entry->name))
		{
			LOG(LogAssetRegistry, Warning, "Path too long, left out: %s/%s", folder, entry->name);
			continue;
		}

		if(entry->b_directory)
		{
			if(!AssetsIsSkippedFolder(entry->name, depth))
			{
				imported += AssetsImportFolder(asset_registry, path, depth + 1, shared_data);
			}
			continue;
		}

		u32 type = AssetsTypeOfSource(entry->name);
		if(type == AssetType_None)
		{
			continue;
		}
		if(AssetsImportFile(asset_registry, path, type, shared_data))
		{
			++imported;
		}
	}

	return imported;
}

global_f u32
AssetRegistryImport(asset_registry_t *asset_registry, char *root, engine_shared_data_t *shared_data)
{
	// What is already imported has to be known for sure: with a half read registry it would write duplicates.
	if(!AssetRegistryScan(asset_registry, root, shared_data))
	{
		LOG(LogAssetRegistry, Error, "Nothing imported, the assets could not be read");
		return 0;
	}
	u32 imported = AssetsImportFolder(asset_registry, root, 0, shared_data);
	if(imported > 0)
	{
		AssetRegistryScan(asset_registry, root, shared_data);
	}
	LOG(LogAssetRegistry, Log, "%u imported", imported);
	return imported;
}

global_f name_t
AssetRegistrySource(asset_registry_t *asset_registry, name_t path, u32 type)
{
	if(!asset_registry)
	{
		LOG(LogAssetRegistry, Warning, "Asked for %s before the assets were scanned", !NameIsNone(path) ? NameText(path) : "(none)");
		return NAME_NONE;
	}
	soft_asset_t soft = { path };
	if(!AssetRegistryIsOfType(asset_registry, soft, type)) // it says why
	{
		if(NameIsNone(path))
		{
			LOG(LogAssetRegistry, Warning, "Asked for the source of no asset");
		}
		return NAME_NONE;
	}
	return AssetFileSource(&AssetRegistryFind(asset_registry, path)->desc);
}


global_f b32
AssetRegistryIsOfType(asset_registry_t *asset_registry, soft_asset_t soft, u32 type)
{
	if(NameIsNone(soft.path))
	{
		return false;
	}
	asset_t *asset = asset_registry ? AssetRegistryFind(asset_registry, soft.path) : 0;
	if(!asset)
	{
		LOG(LogAssetRegistry, Warning, "%s is not an asset of the project", NameText(soft.path));
		return false;
	}
	if(asset->type != type)
	{
		asset_type_desc_t *is = AssetTypeDesc(asset->type);
		asset_type_desc_t *expected = AssetTypeDesc(type);
		LOG(LogAssetRegistry, Warning, "%s is a %s, not a %s", NameText(soft.path), is ? is->name : "(nothing)",
		    expected ? expected->name : "(no such class)");
		return false;
	}
	return true;
}

global_f name_t*
AssetRegistryAssetsOfType(arena_t *arena, asset_registry_t *asset_registry, u32 asset_type, u32 *out_count)
{
	// How many, to ask for just that.
	u32 count = 0;
	for(u32 idx = 0;
		asset_registry && (idx < asset_registry->count);
		++idx)
	{
		count += (asset_registry->assets[idx].type == asset_type) ? 1 : 0;
	}
	*out_count = 0;
	if(count == 0)
	{
		return 0;
	}
	if(arena->used + count * sizeof(name_t) > arena->size)
	{
		LOG(LogAssetRegistry, Error, "No room for the paths of %u assets", count);
		return 0;
	}
	name_t *paths = push_array(arena, count, name_t);
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		if(asset_registry->assets[idx].type == asset_type)
		{
			paths[(*out_count)++] = asset_registry->assets[idx].path;
		}
	}
	return paths;
}
