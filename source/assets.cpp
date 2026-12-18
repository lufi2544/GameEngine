/* date = December 18th 2026 */

static const asset_type_desc_t k_asset_types[] =
{
	{ AssetType_None,    "None",     0        },
	{ AssetType_Mesh,    "Meshes",   ".obj"   },
	{ AssetType_Texture, "Textures", ".png"   },
	{ AssetType_Level,   "Levels",   ".level" },
};
static_assert((ArrayCount(k_asset_types)) == AssetType_Num, "k_asset_types needs one entry per enum_asset_type");

/** Folders under the root that are not the project's assets (the editor's own fonts). */
static const char *k_assets_skipped_folders[] =
{
	"editor",
};

global_f asset_type_desc_t*
AssetTypeDesc(u32 type)
{
	if(type >= AssetType_Num)
	{
		return 0;
	}
	// The table is const: the one cast of this file.
	return (asset_type_desc_t*)&k_asset_types[type];
}

global_f void
AssetRegistryInit(asset_registry_t *registry)
{
	registry->count = 0;
	registry->capacity = ASSETS_MAX;
	registry->b_full = false;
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

/** The asset type of a file name by its extension (without case), AssetType_None if it is not an asset. */
internal_f u32
AssetsTypeOfName(char *name)
{
	u32 name_length = cstr_size(name);
	for(u32 type = AssetType_None + 1;
		type < AssetType_Num;
		++type)
	{
		char *extension = k_asset_types[type].extension;
		u32 extension_length = cstr_size(extension);
		if(name_length <= extension_length)
		{
			continue;
		}
		char *end = name + name_length - extension_length;
		b32 b_match = true;
		for(u32 idx = 0;
			idx < extension_length;
			++idx)
		{
			if(AssetsLower(end[idx]) != extension[idx])
			{
				b_match = false;
				break;
			}
		}
		if(b_match)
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
	char *pa = a->path->to_cstr();
	char *pb = b->path->to_cstr();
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
	u32 folder_length = cstr_size(folder);
	u32 name_length = cstr_size(name);
	if(folder_length + 1 + name_length + 1 > PLATFORM_MAX_PATH)
	{
		return false;
	}
	bytes_copy(dest, folder, folder_length);
	dest[folder_length] = '/';
	bytes_copy(dest + folder_length + 1, name, name_length + 1);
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
AssetsScanFolder(asset_registry_t *registry, char *folder, u32 depth, string_table_t *strings, arena_t *scratch_arena)
{
	// The listing only lives while this folder is scanned (its sub folders use the arena after it).
	u64 used_before = scratch_arena->used;
	platform_directory_list_t list = {};
	if(!PlatformListDirectory(scratch_arena, folder, &list))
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
			MAYORANA_LOG("Assets: path too long, left out: %s/%s", folder, entry->name);
			continue;
		}

		if(entry->b_directory)
		{
			if(!AssetsIsSkippedFolder(entry->name, depth))
			{
				b_ok = AssetsScanFolder(registry, path, depth + 1, strings, scratch_arena);
			}
			continue;
		}

		u32 type = AssetsTypeOfName(entry->name);
		if(type == AssetType_None)
		{
			continue;
		}
		if(registry->count >= registry->capacity)
		{
			MAYORANA_LOG("Assets: more than %u assets, the rest are left out (ASSETS_MAX)", registry->capacity);
			registry->b_full = true;
			b_ok = false;
			break;
		}

		asset_t *asset = &registry->assets[registry->count++];
		asset->type = type;
		asset->path = StringTableRequestString(strings, path);
		char *text = asset->path->to_cstr();
		asset->name = text + cstr_size(folder) + 1;
	}

	scratch_arena->used = used_before;
	return b_ok;
}

global_f b32
AssetRegistryScan(asset_registry_t *registry, char *root, string_table_t *strings, arena_t *scratch_arena)
{
	registry->count = 0;
	registry->b_full = false;

	platform_directory_list_t probe = {};
	u64 used_before = scratch_arena->used;
	b32 b_root_exists = PlatformListDirectory(scratch_arena, root, &probe);
	scratch_arena->used = used_before;
	if(!b_root_exists)
	{
		MAYORANA_LOG("Assets: cannot read the assets folder %s", root);
		return false;
	}

	b32 b_ok = AssetsScanFolder(registry, root, 0, strings, scratch_arena);

	// Insertion sort: a few hundred assets, once per scan.
	for(u32 idx = 1;
		idx < registry->count;
		++idx)
	{
		asset_t moving = registry->assets[idx];
		u32 at = idx;
		while((at > 0) && AssetsLess(&moving, &registry->assets[at - 1]))
		{
			registry->assets[at] = registry->assets[at - 1];
			--at;
		}
		registry->assets[at] = moving;
	}
	return b_ok;
}

global_f asset_t*
AssetRegistryFind(asset_registry_t *registry, string_t *path)
{
	if(!path)
	{
		return 0;
	}
	for(u32 idx = 0;
		idx < registry->count;
		++idx)
	{
		if(registry->assets[idx].path == path)
		{
			return &registry->assets[idx];
		}
	}
	return 0;
}
