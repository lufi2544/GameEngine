/* date = December 23rd 2026 */

/* A script that uses the editor (--script <file>): moves the mouse, clicks, types and looks at what is there, one command per line. It is
 * the real editor, with its windows and its GPU; when the script ends the editor quits.
 *
 *     # An animation, edited and closed.
 *     open ../data/animations/kira.asset
 *     click "Duplicate (Ctrl+D)"
 *     expect dirty ../data/animations/kira.asset
 *
 * Its input is written with the functions the platform layer uses (SetMousePosition...), right after PlatformUpdate: what the real mouse and
 * keyboard do meanwhile does not count. Boxes are found by their text, never by pixels: moving a panel does not break a script.
 *
 * A command waits up to EDITOR_SCRIPT_WAIT_FRAMES for what it needs. If it does not come, the log says which line and what there was, and the
 * editor quits with EngineExitCode_ScriptFailed. The commands are a table: k_editor_script_commands (editor_script.cpp). */

#if WITH_EDITOR

#define EDITOR_SCRIPT_COMMANDS_MAX  256
#define EDITOR_SCRIPT_ARGUMENTS_MAX 4
#define EDITOR_SCRIPT_TEXT_MAX      Kilobyte(16)
#define EDITOR_SCRIPT_REASON_MAX    256
#define EDITOR_SCRIPT_START_FRAME   10  // the first frames have no command buffers left (the start takes them)
#define EDITOR_SCRIPT_WAIT_FRAMES   120

struct editor_script_command_t
{
	u32 command;                                  // its row in k_editor_script_commands
	u32 line;                                     // of the file, from 1
	char *arguments[EDITOR_SCRIPT_ARGUMENTS_MAX]; // in the script's text
	s32 numbers[EDITOR_SCRIPT_ARGUMENTS_MAX];     // the ones that are numbers
};

/* What a command says after a frame of it. */
enum enum_editor_script_result
{
	EditorScriptResult_Working,
	EditorScriptResult_Waiting, // what it needs is not there yet (reason: what there is)
	EditorScriptResult_Done,
	EditorScriptResult_Failed,  // and it is not going to be (reason)

	EditorScriptResult_Num
};

struct editor_script_t
{
	b32 b_running;
	char *file;
	char text[EDITOR_SCRIPT_TEXT_MAX]; // the file, with a 0 after each word
	editor_script_command_t commands[EDITOR_SCRIPT_COMMANDS_MAX];
	u32 command_count;

	// The one being done.
	u32 current;
	u32 stage;         // of the ones that do several things
	u32 step;          // frames of the click, the key... it is doing
	u32 waited;        // frames without what it needs
	char reason[EDITOR_SCRIPT_REASON_MAX];

	u32 window;        // where the mouse and the keyboard are (window_manager.h)
	input_t input;     // as the script left it: what the platform wrote over it is thrown away
};

/** The commands of this text, which it cuts in words and keeps pointing to. False, with the line and why in script->reason, if it is
 * not well written. */
global_f b32
EditorScriptRead(editor_script_t *script, char *text);

/** Reads the file of --script, if there is one. Until its last command is done, the exit code is EngineExitCode_ScriptFailed. */
global_f void
EditorScriptStart(engine_t *engine);

#endif // WITH_EDITOR
