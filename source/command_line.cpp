/* date = December 17th 2026 */

static const command_line_option_desc_t k_command_line_options[] =
{
	{ "scene",      CommandLineKind_Text, "../data/scenes/test_alley.scene", "starting scene (.scene, relative to bin/)" },
	{ "frames",     CommandLineKind_U32,  0, "quit after N frames (with --screenshot: take it at frame N)" },
	{ "screenshot", CommandLineKind_Text, 0, "save a frame as PNG at this path and quit" },
	{ "dump",       CommandLineKind_Text, 0, "on quit, save the live actors and camera as a .scene at this path" },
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
			MAYORANA_LOG("Command line: expected --option, got %s", argument);
			return false;
		}

		char *name = argument + 2;
		command_line_option_desc_t *option = CommandLineFindOption(name);
		if(!option)
		{
			MAYORANA_LOG("Command line: unknown option %s", argument);
			return false;
		}

		if((idx + 1) >= arg_num)
		{
			MAYORANA_LOG("Command line: %s without a value", argument);
			return false;
		}
		char *value = args[idx + 1];

		if(option->kind == CommandLineKind_U32)
		{
			u32 number = 0;
			if(!TextParseU32(value, cstr_size(value), &number))
			{
				MAYORANA_LOG("Command line: %s expects a number, got %s", argument, value);
				return false;
			}
		}

		if(CommandLineFindValue(name))
		{
			MAYORANA_LOG("Command line: %s given twice", argument);
			return false;
		}

		if(g_command_line.value_count >= COMMAND_LINE_MAX_VALUES)
		{
			MAYORANA_LOG("Command line: more than COMMAND_LINE_MAX_VALUES options");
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
		MAYORANA_LOG("CommandLineGet: '%s' is not in k_command_line_options", name);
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
