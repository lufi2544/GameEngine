/* date = December 17th 2026 */

static const command_line_option_desc_t k_command_line_options[] =
{
	{ "project",    CommandLineKind_Text, 0, 0, "the game to open: its folder in projects/ (project.h)" },
	{ "config",     CommandLineKind_Text, CONFIG_ENGINE_FILE, 0, "the engine's configuration (config.h), or none: its defaults (the tests)", AssetsDir },
	{ "level",      CommandLineKind_Text, "test_alley.level", 0, "starting level (.level file, from the project's saved/); without it, the configuration's (game.start_level)", LevelsDir },
	{ "frames",     CommandLineKind_U32,  0, 0, "quit after N frames (with --screenshot: take it at frame N, once every mesh is loaded)" },
	{ "seconds",    CommandLineKind_U32,  0, 0, "quit after N seconds from the first frame (a time, whatever the frames take: the performance tests)" },
	{ "screenshot", CommandLineKind_Text, 0, 0, "save a frame as PNG at this path and quit" },
	{ "dump",       CommandLineKind_Text, 0, 0, "on quit, save the live actors and camera as a .level at this path" },
	{ "log",        CommandLineKind_Text, WITH_EDITOR ? (char*)"editor.log" : (char*)"engine.log", 0, "file the log goes to; the last run's is kept as *_prev.log", LogsDir },
	{ "trace",      CommandLineKind_Text, 0, 0, "record telemetry (trace.h) from the start, to this .trace" },
#if WITH_EDITOR
	{ "tool",       CommandLineKind_Text, 0, 0, "open a tool in this window, instead of the editor (telemetry: editor_tool.cpp)" },
	{ "cook",       CommandLineKind_Text, 0, 0, "write what is marked in Settings > Cook to this file, the game's pack, and quit: no window (cook.h)" },
	{ "asset",      CommandLineKind_Text, 0, 0, "an .asset the editor starts with, open in its tab (\"../data/widgets/hud.asset\")" },
	{ "script",     CommandLineKind_Text, 0, 0, "a file with what to do in the editor, and what there has to be then (editor_script.h). It quits at its end" },
#endif
	{ "time-step",  CommandLineKind_U32,  0, 0, "milliseconds each frame lasts for the game, whatever it took (default: what it took): the same frame N every time" },
	{ "game",       CommandLineKind_Text, 0, 0, "the game's code, instead of the project's (a library, from the project's saved/): the tests" },
	{ "device",     CommandLineKind_Text, "hardware", PLATFORM_RENDER_DEVICES, "GPU to render with: hardware, or warp (Windows: D3D11 in software, same image on every PC)" },
	{ "width",      CommandLineKind_U32,  0, 0, "size of the drawing area in pixels, with --height (default: the usual window)" },
	{ "height",     CommandLineKind_U32,  0, 0, "see --width" },
	{ "window",     CommandLineKind_Text, "normal", "normal|minimized", "normal, or minimized: opened minimized without taking the focus (the tests, out of the way of whoever works)" },
	{ "view",       CommandLineKind_Text, "normal", "normal|ids", "what the screen shows: normal, or ids (a flat colour per entity: the picking ID buffer)" },
	{ "perf",       CommandLineKind_Text, "off", "off|on", "on: the performance overlay (F3) starts open" },
};

// The defaults with a folder, joined: one per option, so what CommandLineGet returns lives as long as the program.
global char g_command_line_default_paths[ArrayCount(k_command_line_options)][PLATFORM_MAX_PATH];

internal_f command_line_option_desc_t*
CommandLineFindOption(char *name)
{
	for(u32 idx = 0;
		idx < ArrayCount(k_command_line_options);
		++idx)
	{
		if(cstr_compare(k_command_line_options[idx].name, name))
		{
			// k_ tables are the only const: the cast lives here.
			return (command_line_option_desc_t*)&k_command_line_options[idx];
		}
	}
	return 0;
}

/** True if value is one of the '|' separated choices. */
internal_f b32
CommandLineIsChoice(char *choices, char *value)
{
	u32 value_size = cstr_size(value);
	char *at = choices;
	while(*at)
	{
		char *choice = at;
		u32 choice_size = 0;
		while(at[choice_size] && (at[choice_size] != '|'))
		{
			++choice_size;
		}

		b32 b_same = (choice_size == value_size);
		for(u32 idx = 0;
			b_same && (idx < choice_size);
			++idx)
		{
			b_same = (choice[idx] == value[idx]);
		}
		if(b_same)
		{
			return true;
		}

		at += choice_size;
		if(*at == '|')
		{
			++at;
		}
	}
	return false;
}

internal_f command_line_value_t*
CommandLineFindValue(char *name)
{
	for(u32 idx = 0;
		idx < g_command_line.value_count;
		++idx)
	{
		if(cstr_compare(g_command_line.values[idx].name, name))
		{
			return &g_command_line.values[idx];
		}
	}
	return 0;
}

global_f s32
CommandLineSplit(char *text, char *storage, char **args, s32 max)
{
	s32 count = 0;
	char *at = text;
	char *out = storage;
	for(;;)
	{
		while((*at == ' ') || (*at == '\t'))
		{
			++at;
		}
		if(*at == 0)
		{
			return count;
		}
		if(count == max)
		{
			return -1;
		}
		args[count] = out;

		b32 b_in_quotes = false;
		while(*at && (b_in_quotes || ((*at != ' ') && (*at != '\t'))))
		{
			// Backslashes are normal letters (paths), unless a quote comes after them: there each pair is one backslash,
			// and one left over makes the quote a letter. Not in the program's path, the first argument.
			u32 backslashes = 0;
			while((count > 0) && (at[backslashes] == '\\'))
			{
				++backslashes;
			}
			b32 b_quote_after = (at[backslashes] == '"');
			u32 to_write = b_quote_after ? (backslashes / 2) : backslashes;
			for(u32 idx = 0;
				idx < to_write;
				++idx)
			{
				*out++ = '\\';
			}
			at += backslashes;

			if(!b_quote_after)
			{
				if(backslashes == 0)
				{
					*out++ = *at++;
				}
				continue;
			}
			if(backslashes & 1)
			{
				*out++ = '"';
			}
			else if((count > 0) && b_in_quotes && (at[1] == '"')) // "" inside quotes: a quote
			{
				*out++ = '"';
				++at;
			}
			else
			{
				b_in_quotes = !b_in_quotes;
			}
			++at;
		}
		if(*at)
		{
			++at; // the space: its place is the 0's, so storage is always enough
		}
		*out++ = 0;
		++count;
	}
}

global_f b32
CommandLineInit(s32 arg_num, char **args)
{
	g_command_line.value_count = 0;

	for(s32 idx = 1;
		idx < arg_num;
		idx += 2)
	{
		char *argument = args[idx];
		if((argument[0] != '-') || (argument[1] != '-'))
		{
			LOG(LogCommandLine, Error, "Expected --option, got %s", argument);
			return false;
		}

		char *name = argument + 2;
		command_line_option_desc_t *option = CommandLineFindOption(name);
		if(!option)
		{
			LOG(LogCommandLine, Error, "Unknown option %s", argument);
			return false;
		}

		if((idx + 1) >= arg_num)
		{
			LOG(LogCommandLine, Error, "%s without a value", argument);
			return false;
		}
		char *value = args[idx + 1];

		if(option->kind == CommandLineKind_U32)
		{
			u32 number = 0;
			if(!TextParseU32(value, cstr_size(value), &number))
			{
				LOG(LogCommandLine, Error, "%s expects a number, got %s", argument, value);
				return false;
			}
		}

		if(option->choices && !CommandLineIsChoice(option->choices, value))
		{
			LOG(LogCommandLine, Error, "%s must be one of %s, got %s", argument, option->choices, value);
			return false;
		}

		if(CommandLineFindValue(name))
		{
			LOG(LogCommandLine, Error, "%s given twice", argument);
			return false;
		}

		if(g_command_line.value_count >= COMMAND_LINE_MAX_VALUES)
		{
			LOG(LogCommandLine, Error, "More than COMMAND_LINE_MAX_VALUES options");
			return false;
		}

		command_line_value_t *entry = &g_command_line.values[g_command_line.value_count++];
		entry->name = name;
		entry->value = value;
	}
	return true;
}

global_f char*
CommandLineGet(char *name)
{
	command_line_option_desc_t *option = CommandLineFindOption(name);
	if(!option)
	{
		LOG(LogCommandLine, Error, "CommandLineGet: '%s' is not in k_command_line_options", name);
		return 0;
	}

	command_line_value_t *entry = CommandLineFindValue(name);
	if(entry)
	{
		return entry->value;
	}
	if(option->default_dir && option->default_value)
	{
		// Every time the same text in the same place: harmless if two threads ask at once.
		u32 option_index = (u32)(option - (command_line_option_desc_t*)k_command_line_options);
		return PathsJoin(g_command_line_default_paths[option_index], PLATFORM_MAX_PATH, option->default_dir(), option->default_value);
	}
	return option->default_value;
}

global_f b32
CommandLineHas(char *name)
{
	return CommandLineFindValue(name) != 0;
}

global_f b32
CommandLineGetU32(char *name, u32 *out)
{
	char *value = CommandLineGet(name);
	if(!value)
	{
		return false;
	}
	return TextParseU32(value, cstr_size(value), out);
}
