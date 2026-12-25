/* date = December 19th 2026 */

/* paths.h. */

enum enum_engine_path
{
	EnginePath_Engine,
	EnginePath_Bin,
	EnginePath_Assets,
	EnginePath_Levels,
	EnginePath_Actors,
	EnginePath_Addons,
	EnginePath_Animations,
	EnginePath_Widgets,
	EnginePath_Blueprints,
	EnginePath_Shaders,
	EnginePath_EngineContent,
	EnginePath_EditorContent,
	EnginePath_Logs,
	EnginePath_Screenshots,
	EnginePath_Traces,
	EnginePath_Loaded,

	EnginePath_Num
};

struct engine_path_desc_t
{
	u32 path;       // enum_engine_path
	char *relative; // from bin/, ending in '/'
};

static const engine_path_desc_t k_engine_paths[] =
{
	{ EnginePath_Engine,        "../"                                },
	{ EnginePath_Bin,           "./"                                 },
	{ EnginePath_Assets,        "../data/"                           },
	{ EnginePath_Levels,        "../data/levels/"                    },
	{ EnginePath_Actors,        "../data/actors/"                    },
	{ EnginePath_Addons,        "../data/addons/"                    },
	{ EnginePath_Animations,    "../data/animations/"                },
	{ EnginePath_Widgets,       "../data/widgets/"                   },
	{ EnginePath_Blueprints,    "../data/blueprints/"                },
	{ EnginePath_Shaders,       "../data/" PLATFORM_SHADERS_FOLDER   },
	{ EnginePath_EngineContent, "../data/engine/"                    },
	{ EnginePath_EditorContent, "../data/editor/"                    },
	{ EnginePath_Logs,          "../logs/"                           },
	{ EnginePath_Screenshots,   "../screenshots/"                    },
	{ EnginePath_Traces,        "../traces/"                         },
	{ EnginePath_Loaded,        "loaded/"                            },
};
static_assert((ArrayCount(k_engine_paths)) == EnginePath_Num, "Every engine path needs its row, in enum order");

// The executable's folder, whole, without the last '/': written once by PathsInit, read-only after (any thread).
global char g_paths_bin_folder[PLATFORM_MAX_PATH];

// What the executable is called, without its extension: the same.
global char g_paths_executable_name[PLATFORM_MAX_PATH];

/* The folders that are in the user's own once there is one (PathsSetUserDir). */
struct paths_user_folder_t
{
	u32 path;       // enum_engine_path
	char *relative; // in the user's folder, ending in '/'
};

static const paths_user_folder_t k_paths_user_folders[] =
{
	{ EnginePath_Logs,        "logs/"        },
	{ EnginePath_Screenshots, "screenshots/" },
	{ EnginePath_Traces,      "traces/"      },
};

global char g_paths_user_folders[ArrayCount(k_paths_user_folders)][PLATFORM_MAX_PATH]; // whole; "" = next to the program
global b32 g_paths_has_user_dir;

internal_f char*
PathsDir(u32 path)
{
	for(u32 idx = 0;
		g_paths_has_user_dir && (idx < ArrayCount(k_paths_user_folders));
		++idx)
	{
		if(k_paths_user_folders[idx].path == path)
		{
			return g_paths_user_folders[idx];
		}
	}
	return k_engine_paths[path].relative; // k_ tables are the only const: the string is never written
}

global_f char* EngineDir()        { return PathsDir(EnginePath_Engine); }
global_f char* BinDir()           { return PathsDir(EnginePath_Bin); }
global_f char* AssetsDir()        { return PathsDir(EnginePath_Assets); }
global_f char* LevelsDir()        { return PathsDir(EnginePath_Levels); }
global_f char* ActorsDir()        { return PathsDir(EnginePath_Actors); }
global_f char* AddonsDir()        { return PathsDir(EnginePath_Addons); }
global_f char* BlueprintsDir()    { return PathsDir(EnginePath_Blueprints); }
global_f char* AnimationsDir()    { return PathsDir(EnginePath_Animations); }
global_f char* WidgetsDir()       { return PathsDir(EnginePath_Widgets); }
global_f char* ShadersDir()       { return PathsDir(EnginePath_Shaders); }
global_f char* EngineContentDir() { return PathsDir(EnginePath_EngineContent); }
global_f char* EditorContentDir() { return PathsDir(EnginePath_EditorContent); }
global_f char* LogsDir()          { return PathsDir(EnginePath_Logs); }
global_f char* ScreenshotsDir()   { return PathsDir(EnginePath_Screenshots); }
global_f char* TracesDir()        { return PathsDir(EnginePath_Traces); }
global_f char* LoadedDir()        { return PathsDir(EnginePath_Loaded); }

global_f char*
PathsExecutableName()
{
	return g_paths_executable_name;
}

global_f b32
PathsSetUserDir(char *dir)
{
	g_paths_has_user_dir = false;
	if(!PlatformCreateDirectory(dir))
	{
		LOG(LogPlatform, Error, "The user's folder %s could not be made", dir);
		return false;
	}
	for(u32 idx = 0;
		idx < ArrayCount(k_paths_user_folders);
		++idx)
	{
		if(!PathsJoin(g_paths_user_folders[idx], PLATFORM_MAX_PATH, dir, k_paths_user_folders[idx].relative))
		{
			return false; // it says why
		}
	}
	g_paths_has_user_dir = true;
	return true;
}

// The game's folder, from the configuration: written once by PathsSetGameDir (ConfigBoot), read-only after (any thread).
global char g_paths_game_dir[PLATFORM_MAX_PATH];

global_f void
PathsSetGameDir(char *dir)
{
	// Empty or too long: the content folder, said.
	u32 length = dir ? cstr_size(dir) : 0;
	if((length == 0) || (length + 2 > sizeof(g_paths_game_dir)))
	{
		LOG(LogPlatform, Error, "The game's folder (game.dir) is empty or too long: %s is used", AssetsDir());
		dir = AssetsDir();
		length = cstr_size(dir);
	}

	// Copied, ending in '/' as every folder here.
	bytes_copy(g_paths_game_dir, dir, length);
	if((dir[length - 1] != '/') && (dir[length - 1] != '\\'))
	{
		g_paths_game_dir[length++] = '/';
	}
	g_paths_game_dir[length] = 0;
}

global_f char*
GameDir()
{
	MAYORANA_ASSERT(g_paths_game_dir[0] != 0); // asked before the configuration said it (ConfigBoot)
	return g_paths_game_dir;
}

global_f char*
GameAssetDir()
{
	// Today the same folder: the game's assets are right in it. The project pipeline will give them a folder of their own.
	return GameDir();
}

internal_f b32
PathsIsSeparator(char c)
{
	return (c == '/') || (c == '\\');
}

global_f b32
PathsInit()
{
	char executable[PLATFORM_MAX_PATH];
	if(!PlatformExecutablePath(executable, sizeof(executable)))
	{
		LOG(LogPlatform, Error, "PathsInit: where the executable is is not known: paths start where it was opened");
		return false;
	}
	// Its folder: up to the last separator.
	u32 length = cstr_size(executable);
	while((length > 0) && !PathsIsSeparator(executable[length - 1]))
	{
		--length;
	}

	// What it is called: after it, up to the extension.
	char *name = executable + length;
	u32 name_length = cstr_size(name);
	u32 extension_length = cstr_size((char*)PLATFORM_EXE(""));
	if((name_length > extension_length) && cstr_compare(name + name_length - extension_length, (char*)PLATFORM_EXE("")))
	{
		name_length -= extension_length;
	}
	bytes_copy(g_paths_executable_name, name, name_length);
	g_paths_executable_name[name_length] = 0;

	if(length > 0)
	{
		--length; // without the separator
	}
	bytes_copy(g_paths_bin_folder, executable, length);
	g_paths_bin_folder[length] = 0;
	return PlatformSetWorkingDirectory(g_paths_bin_folder);
}

global_f char*
PathsJoin(char *out, u32 capacity, char *dir, char *relative)
{
	u32 dir_length = cstr_size(dir);
	u32 relative_length = cstr_size(relative);
	u32 separator = ((dir_length > 0) && !PathsIsSeparator(dir[dir_length - 1])) ? 1 : 0;
	if(dir_length + separator + relative_length + 1 > capacity)
	{
		LOG(LogPlatform, Error, "PathsJoin: %s and %s do not fit in %u chars", dir, relative, capacity);
		return 0;
	}
	bytes_copy(out, dir, dir_length);
	if(separator)
	{
		out[dir_length] = '/';
	}
	bytes_copy(out + dir_length + separator, relative, relative_length);
	out[dir_length + separator + relative_length] = 0;
	return out;
}

global_f char*
PathsNextFreeName(char *out, u32 capacity, char *folder, char *prefix, char *extension)
{
	PlatformCreateDirectory(folder);
	for(u32 number = 0;
		number < 1000;
		++number)
	{
		char name[64];
		text_format(name, sizeof(name), "%s%03u%s", prefix, number, extension);
		if(!PathsJoin(out, capacity, folder, name))
		{
			return 0;
		}
		if(!PlatformFileExists(out))
		{
			return out;
		}
	}
	LOG(LogPlatform, Warning, "There are already 1000 %s*%s in %s", prefix, extension, folder);
	return 0;
}

/** Absolute: starts at the root ('/'), or with a drive ("C:"), or a share ("\\server"). */
internal_f b32
PathsIsAbsolute(char *path)
{
	return PathsIsSeparator(path[0]) || ((path[0] != 0) && (path[1] == ':'));
}

global_f char*
PathsAbsolute(char *out, u32 capacity, char *path)
{
	char whole[PLATFORM_MAX_PATH * 2];
	if(PathsIsAbsolute(path))
	{
		text_format(whole, sizeof(whole), "%s", path);
	}
	else
	{
		if(!g_paths_bin_folder[0])
		{
			LOG(LogPlatform, Error, "PathsAbsolute: PathsInit has not found the executable's folder");
			return 0;
		}
		text_format(whole, sizeof(whole), "%s/%s", g_paths_bin_folder, path);
	}

	// Part by part: "." goes, ".." takes the last one out. What starts it (the root, the drive) is kept.
	u32 root = 0;
	if((whole[0] != 0) && (whole[1] == ':'))
	{
		root = 2; // the drive
	}
	while(PathsIsSeparator(whole[root]))
	{
		++root;
	}
	if(root + 1 > capacity)
	{
		LOG(LogPlatform, Error, "PathsAbsolute: %s does not fit in %u chars", path, capacity);
		return 0;
	}
	bytes_copy(out, whole, root);
	u32 written = root;
	u32 at = root;
	while(whole[at])
	{
		u32 part_begin = at;
		while(whole[at] && !PathsIsSeparator(whole[at]))
		{
			++at;
		}
		u32 part_length = at - part_begin;
		while(PathsIsSeparator(whole[at]))
		{
			++at;
		}
		if((part_length == 0) || ((part_length == 1) && (whole[part_begin] == '.')))
		{
			continue;
		}
		if((part_length == 2) && (whole[part_begin] == '.') && (whole[part_begin + 1] == '.'))
		{
			// Back to the separator before the last part (never above what starts the path).
			while((written > root) && !PathsIsSeparator(out[written - 1]))
			{
				--written;
			}
			if(written > root)
			{
				--written;
			}
			continue;
		}
		u32 separator = (written > root) ? 1 : 0;
		if(written + separator + part_length + 1 > capacity)
		{
			LOG(LogPlatform, Error, "PathsAbsolute: %s does not fit in %u chars", path, capacity);
			return 0;
		}
		if(separator)
		{
			out[written++] = '/';
		}
		bytes_copy(out + written, whole + part_begin, part_length);
		written += part_length;
	}
	out[written] = 0;
	return out;
}
