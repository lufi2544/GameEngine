/* date = December 17th 2026 */

static const command_line_option_desc_t k_command_line_options[] =
{
	{ "level",      CommandLineKind_Text, "../data/levels/test_alley.level", 0, "starting level (.level file, relative to bin/)" },
	{ "frames",     CommandLineKind_U32,  0, 0, "quit after N frames (with --screenshot: take it at frame N, once every mesh is loaded)" },
	{ "screenshot", CommandLineKind_Text, 0, 0, "save a frame as PNG at this path and quit" },
	{ "dump",       CommandLineKind_Text, 0, 0, "on quit, save the live actors and camera as a .level at this path" },
	{ "device",     CommandLineKind_Text, "hardware", "hardware|warp", "GPU to render with: hardware, or warp (D3D11 in software, same image on every PC)" },
	{ "width",      CommandLineKind_U32,  0, 0, "size of the drawing area in pixels, with --height (default: the usual window)" },
	{ "height",     CommandLineKind_U32,  0, 0, "see --width" },
	{ "view",       CommandLineKind_Text, "normal", "normal|ids", "what the screen shows: normal, or ids (a flat colour per entity: the picking ID buffer)" },
};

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
