/* date = December 18th 2026 */

/* The engine's log: LOG(LogAssetRegistry, Warning, "%s has no source", path);
 *
 * - Category: which system says it (log_categories_engine.h; the game will have its own file). Each one has its maximum
 *   verbosity: what goes past it is not even formatted.
 * - Verbosity, from less to more detail: Error (something did not work), Warning (it goes on, but somebody should look),
 *   Log (what is going on), Verbose (detail for debugging that system, hidden unless its category asks for it).
 * - Format: text_format's (mayorana.h), the usual %s %u %d %.3f... of printf without the C runtime.
 *
 * Every line goes to the console and to g_log, a ring with the last LOG_LINES_MAX lines, which the editor shows. Any
 * thread can write and any thread can read, without locks. It needs no initialisation and no arena: it has to work from
 * the first line of main, before there is memory.
 *
 * And to a file (LogOpenFile, at the start of main): each line as it is written, with its time, so after a crash the last
 * ones are there.
 *
 * MAYORANA_LOG is MayoranaFramework's own (only to the console). Engine code uses LOG. */

enum enum_log_verbosity
{
	LogVerbosity_Error,
	LogVerbosity_Warning,
	LogVerbosity_Log,
	LogVerbosity_Verbose,

	LogVerbosity_Num
};

struct log_category_desc_t
{
	u32 category;
	char *name;
	u32 max_verbosity; // enum_log_verbosity: the most detailed one that is written
};

#include "log_categories_engine.h"

#define LOG_LINES_MAX 1024
#define LOG_LINE_MAX  256  // chars of one line in the ring, with the 0. Longer ones end in "..."
#define LOG_TEXT_MAX  2048 // of one LOG, which can be several lines (shader errors)
#define LOG_PREFIX_MAX 64  // "[LogAssetRegistry] Warning: "

struct log_line_t
{
	volatile s32 sequence; // its number + 1 once it is whole, 0 while it is being written (or never was)
	u32 category;
	u32 verbosity;
	u32 length;
	char text[LOG_LINE_MAX]; // no category, no line end, 0 terminated
};

struct log_t
{
	log_line_t lines[LOG_LINES_MAX]; // line number n is in n % LOG_LINES_MAX
	volatile s32 written;            // lines so far, the ones already gone included
	platform_append_file_t file;     // set once, before there are other threads
};

#define LOG(category, verbosity, format, ...)                                        \
	do                                                                               \
	{                                                                                \
		if(LogIsEnabled(category, LogVerbosity_##verbosity))                         \
		{                                                                            \
			LogWrite(category, LogVerbosity_##verbosity, format, ##__VA_ARGS__);     \
		}                                                                            \
	} while(0)

global_f log_category_desc_t*
LogCategoryDesc(u32 category);

/** "Error", "Warning", "Log", "Verbose". */
global_f char*
LogVerbosityName(u32 verbosity);

global_f b32
LogIsEnabled(u32 category, u32 verbosity);

/** What LOG calls. Any thread. A text with line ends is several lines. */
global_f void
LogWrite(u32 category, u32 verbosity, char *format, ...);

/** From now on every line goes to this file too, and first the ones there already are. What the file had (the last run) is
 * kept as "<name>_prev.<extension>"; its folder is made if it is not there. False (logged) if it cannot be opened, for
 * example because another editor is writing it: the log goes on without a file. */
global_f b32
LogOpenFile(char *path);

global_f void
LogCloseFile();

/** A line as the console, the file and the clipboard have it: "[LogEditor] Warning: text", without line end. */
global_f u32
LogFormatLine(u32 category, u32 verbosity, char *text, char *dest, u32 capacity);

/** How many lines have been written since the start. The ones still in the ring: the last LOG_LINES_MAX. */
global_f u32
LogLinesWritten();

/** A copy of line `number` (0 = the first ever). False if it is not in the ring any more, or is still being written. */
global_f b32
LogReadLine(u32 number, log_line_t *out);
