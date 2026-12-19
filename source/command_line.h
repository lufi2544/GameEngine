/* date = December 17th 2026 */

/* The command line, parsed once at startup (CommandLineInit) and then asked by name wherever an option is needed:
 *
 *     char *level = CommandLineGet("level");
 *     u32 frames = 0;
 *     if(CommandLineGetU32("frames", &frames)) { ... }
 *
 * Syntax: engine.exe --name value --name value ... Every option is declared in k_command_line_options
 * (command_line.cpp) with its kind and default: an unknown option, a missing value or a bad number stops the game
 * before it starts. Values point into the process arguments, alive the whole run. */

#define COMMAND_LINE_MAX_VALUES 32

enum enum_command_line_kind
{
	CommandLineKind_Text,
	CommandLineKind_U32,
};

struct command_line_option_desc_t
{
	char *name;          // without the "--"
	u32 kind;            // enum_command_line_kind
	char *default_value; // what CommandLineGet returns when the option is not given; 0 = nothing
	char *choices;       // Text only: the valid values separated by '|' ("hardware|warp"); 0 = any value
	char *description;
	char *(*default_dir)(); // with default_value: it is a file of this folder (paths.h), joined when asked; 0 = as it is
};

struct command_line_value_t
{
	char *name;  // points into the arguments, after the "--"
	char *value;
};

struct command_line_t
{
	command_line_value_t values[COMMAND_LINE_MAX_VALUES];
	u32 value_count;
};

global command_line_t g_command_line;

/** The text of the command line cut into arguments, with the rules of Windows: spaces separate, "..." keeps them, and \"
 * is a quote. storage: at least as big as the text, with its 0. Returns how many, or -1 if there are more than max. */
global_f s32
CommandLineSplit(char *text, char *storage, char **args, s32 max);

/** Parses and validates the arguments into g_command_line. Returns false, logging why, if they are not valid. */
global_f b32
CommandLineInit(s32 arg_num, char **args);

/** The value given for the option, or its default (0 if it has none). Asking for an option that is not declared in
 * k_command_line_options is a programming error: it logs and returns 0. */
global_f char*
CommandLineGet(char *name);

/** True if the option was given on the command line (defaults do not count). */
global_f b32
CommandLineHas(char *name);

/** A U32 option: false if it was not given and has no default. Init already checked the number is valid. */
global_f b32
CommandLineGetU32(char *name, u32 *out);
