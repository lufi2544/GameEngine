/* date = December 23rd 2026 */

/* content.h. */

struct content_t
{
	buffer_t pack; // the whole file, mapped; data 0 = none is open: the folders
	pack_file_t *files;
	u32 file_count;
	char *paths;

	content_filter_t *filter; // 0 = every file
	void *filter_user;
};

// Written at start (and by the editor between two levels), read by any thread.
global content_t g_content;

internal_f char
ContentPathChar(char c)
{
	if((c >= 'A') && (c <= 'Z'))
	{
		return (char)(c - 'A' + 'a');
	}
	return (c == '\\') ? '/' : c;
}

global_f u32
ContentPathHash(char *path)
{
	u32 hash = 2166136261u; // FNV-1a
	for(char *at = path;
		*at;
		++at)
	{
		hash = (hash ^ (u8)ContentPathChar(*at)) * 16777619u;
	}
	return hash;
}

/** True if path starts with these characters, written any way. */
internal_f b32
ContentPathStarts(char *path, char *start, u32 length)
{
	for(u32 idx = 0;
		idx < length;
		++idx)
	{
		if(!path[idx] || (ContentPathChar(path[idx]) != ContentPathChar(start[idx])))
		{
			return false;
		}
	}
	return true;
}

global_f b32
ContentOpenPack(char *path)
{
	ContentClosePack();
	buffer_t pack = {};
	if(!PlatformMapFile(path, &pack))
	{
		LOG(LogPlatform, Error, "%s could not be opened (error %u)", path, PlatformLastError());
		return false;
	}

	// The footer says where the rest is: everything it says has to be inside the file.
	pack_footer_t footer = {};
	b32 b_ok = (pack.size >= sizeof(footer));
	if(b_ok)
	{
		bytes_copy(&footer, pack.data + pack.size - sizeof(footer), sizeof(footer));
		b_ok = (footer.magic == PACK_MAGIC) && (footer.version == PACK_VERSION) && (footer.pack_size == pack.size) &&
		       (footer.files_offset <= pack.size) && ((footer.files_offset % 8) == 0) &&
		       ((u64)footer.file_count * sizeof(pack_file_t) <= pack.size - footer.files_offset) &&
		       (footer.paths_offset <= pack.size) && (footer.paths_size <= pack.size - footer.paths_offset) &&
		       (footer.paths_size > 0) && (pack.data[footer.paths_offset + footer.paths_size - 1] == 0);
	}
	pack_file_t *files = b_ok ? (pack_file_t*)(pack.data + footer.files_offset) : 0;
	for(u32 idx = 0;
		b_ok && (idx < footer.file_count);
		++idx)
	{
		b_ok = (files[idx].offset <= pack.size) && (files[idx].size <= pack.size - files[idx].offset) &&
		       (files[idx].path_offset < footer.paths_size);
	}
	if(!b_ok)
	{
		LOG(LogPlatform, Error, "%s is cut, broken or of another version: cook the game again", path);
		PlatformUnmapFile(&pack);
		return false;
	}

	g_content.pack = pack;
	g_content.files = files;
	g_content.file_count = footer.file_count;
	g_content.paths = (char*)pack.data + footer.paths_offset;
	LOG(LogPlatform, Log, "%s: %u files, %u KB", path, footer.file_count, (u32)(pack.size / 1024));
	return true;
}

global_f b32
ContentIsCooked()
{
	return g_content.pack.data != 0;
}

global_f void
ContentClosePack()
{
	if(g_content.pack.data)
	{
		PlatformUnmapFile(&g_content.pack);
	}
	g_content.pack = {};
	g_content.files = 0;
	g_content.file_count = 0;
	g_content.paths = 0;
}

/** The row of the file in the open pack, 0 if it is not in it. */
internal_f pack_file_t*
ContentFindPacked(char *path)
{
	u32 hash = ContentPathHash(path);
	u32 length = cstr_size(path);
	for(u32 idx = 0;
		idx < g_content.file_count;
		++idx)
	{
		pack_file_t *file = &g_content.files[idx];
		char *packed_path = g_content.paths + file->path_offset;
		if((file->path_hash == hash) && ContentPathStarts(packed_path, path, length) && (packed_path[length] == 0))
		{
			return file;
		}
	}
	return 0;
}

internal_f b32
ContentPassesFilter(char *path)
{
	return !g_content.filter || g_content.filter(g_content.filter_user, path);
}

global_f void
ContentSetFilter(content_filter_t *filter, void *user)
{
	g_content.filter = filter;
	g_content.filter_user = user;
}

global_f b32
ContentRead(arena_t *arena, char *path, buffer_t *out)
{
	*out = {};
	if(!ContentPassesFilter(path))
	{
		LOG(LogPlatform, Warning, "%s is not in the cook (Settings > Cook)", path);
		return false;
	}
	if(!g_content.pack.data)
	{
		return PlatformReadFile(arena, path, out);
	}

	pack_file_t *file = ContentFindPacked(path);
	if(!file)
	{
		LOG(LogPlatform, Warning, "%s is not in the game's pack", path);
		return false;
	}
	if(arena->used + file->size + 1 > arena->size)
	{
		LOG(LogPlatform, Error, "%s (%llu bytes) does not fit in the arena", path, file->size);
		return false;
	}
	// Copied: who reads it may write on it, and expects the 0 at its end.
	out->data = (u8*)push_size(arena, file->size + 1);
	out->size = file->size;
	bytes_copy(out->data, g_content.pack.data + file->offset, (u32)file->size);
	out->data[file->size] = 0;
	return true;
}

global_f b32
ContentExists(char *path)
{
	if(!ContentPassesFilter(path))
	{
		return false;
	}
	return g_content.pack.data ? (ContentFindPacked(path) != 0) : PlatformFileExists(path);
}

/** The folders and files right under a folder of the pack. The entries are pushed one after another, their names in the pack: a folder's
 * is copied, it has to end there. */
internal_f b32
ContentListPacked(arena_t *arena, char *path, platform_directory_list_t *out)
{
	// Without its last '/': "../data/" and "../data" are the same.
	u32 folder_length = cstr_size(path);
	while((folder_length > 0) && (ContentPathChar(path[folder_length - 1]) == '/'))
	{
		--folder_length;
	}

	// As many as there are files under it, at most. A name is not longer than its path.
	u32 max = 0;
	u64 names_size = 0;
	for(u32 idx = 0;
		idx < g_content.file_count;
		++idx)
	{
		char *file = g_content.paths + g_content.files[idx].path_offset;
		if(ContentPathStarts(file, path, folder_length) && (file[folder_length] == '/'))
		{
			++max;
			names_size += cstr_size(file) - folder_length;
		}
	}
	u64 entries_size = (u64)max * sizeof(platform_directory_entry_t);
	if((max == 0) || (arena->used + entries_size + names_size + 16 > arena->size))
	{
		return false;
	}
	out->entries = (platform_directory_entry_t*)push_size(arena, entries_size);
	char *names = (char*)push_size(arena, names_size);
	for(u32 idx = 0;
		idx < g_content.file_count;
		++idx)
	{
		char *file = g_content.paths + g_content.files[idx].path_offset;
		if(!ContentPathStarts(file, path, folder_length) || (file[folder_length] != '/'))
		{
			continue;
		}

		// Up to the next '/': a folder. To the end: a file.
		char *name = file + folder_length + 1;
		u32 length = 0;
		while(name[length] && (name[length] != '/'))
		{
			++length;
		}
		b32 b_directory = (name[length] == '/');
		b32 b_listed = false;
		for(u32 entry = 0;
			b_directory && !b_listed && (entry < out->count);
			++entry)
		{
			platform_directory_entry_t *it = &out->entries[entry];
			b_listed = it->b_directory && (cstr_size(it->name) == length) && ContentPathStarts(it->name, name, length);
		}
		if(b_listed)
		{
			continue;
		}
		bytes_copy(names, name, length);
		names[length] = 0;
		out->entries[out->count].name = names;
		out->entries[out->count].b_directory = b_directory;
		++out->count;
		names += length + 1;
	}
	return true;
}

global_f b32
ContentListDirectory(arena_t *arena, char *path, platform_directory_list_t *out)
{
	*out = {};
	b32 b_ok = g_content.pack.data ? ContentListPacked(arena, path, out) : PlatformListDirectory(arena, path, out);

	// Without the files that are filtered out.
	u32 kept = 0;
	for(u32 idx = 0;
		b_ok && (idx < out->count);
		++idx)
	{
		char file[PLATFORM_MAX_PATH];
		platform_directory_entry_t entry = out->entries[idx];
		if(entry.b_directory || !g_content.filter || !PathsJoin(file, sizeof(file), path, entry.name) || ContentPassesFilter(file))
		{
			out->entries[kept++] = entry;
		}
	}
	out->count = kept;
	return b_ok;
}
