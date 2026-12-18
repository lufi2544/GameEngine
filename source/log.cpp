/* date = December 18th 2026 */

global log_t g_log;

static char *const k_log_verbosity_names[] =
{
	"Error",   // LogVerbosity_Error
	"Warning", // LogVerbosity_Warning
	"Log",     // LogVerbosity_Log
	"Verbose", // LogVerbosity_Verbose
};
static_assert((ArrayCount(k_log_verbosity_names)) == LogVerbosity_Num, "Every verbosity has its name");

global_f log_category_desc_t*
LogCategoryDesc(u32 category)
{
	if(category >= LogCategory_EngineNum)
	{
		category = LogEngine;
	}
	return (log_category_desc_t*)&k_log_categories_engine[category]; // k_ table
}

global_f char*
LogVerbosityName(u32 verbosity)
{
	return (verbosity < LogVerbosity_Num) ? k_log_verbosity_names[verbosity] : (char*)"?";
}

global_f b32
LogIsEnabled(u32 category, u32 verbosity)
{
	return verbosity <= LogCategoryDesc(category)->max_verbosity;
}

/** One line into the ring. Its place is taken with one atomic, so two threads never write the same one (they would have
 * to be LOG_LINES_MAX lines apart). sequence goes to 0 first and to its number last: who reads knows if it is whole. */
internal_f void
LogStoreLine(u32 category, u32 verbosity, char *text, u32 length)
{
	u32 number = (u32)PlatformAtomicIncrement(&g_log.written) - 1;
	log_line_t *line = &g_log.lines[number % LOG_LINES_MAX];
	PlatformAtomicExchange(&line->sequence, 0);

	b32 b_cut = (length > LOG_LINE_MAX - 1);
	if(b_cut)
	{
		length = LOG_LINE_MAX - 1;
	}
	line->category = category;
	line->verbosity = verbosity;
	line->length = length;
	bytes_copy(line->text, text, length);
	if(b_cut)
	{
		line->text[length - 3] = '.';
		line->text[length - 2] = '.';
		line->text[length - 1] = '.';
	}
	line->text[length] = 0;

	PlatformAtomicExchange(&line->sequence, (s32)(number + 1));
}

global_f void
LogWrite(u32 category, u32 verbosity, char *format, ...)
{
	char text[LOG_TEXT_MAX];
	va_list args;
	va_start(args, format);
	u32 length = TextFormatArgs(text, sizeof(text), format, args);
	va_end(args);

	u32 start = 0;
	for(u32 at = 0;
		at <= length;
		++at)
	{
		if((at < length) && (text[at] != '\n'))
		{
			continue;
		}
		u32 end = at;
		if((end > start) && (text[end - 1] == '\r'))
		{
			--end;
		}
		if(end > start)
		{
			LogStoreLine(category, verbosity, &text[start], end - start);
		}
		start = at + 1;
	}

	// The console, in one write so the lines of two threads do not mix: "[LogEditor] Warning: text".
	char console[LOG_TEXT_MAX + 64];
	char *verbosity_name = (verbosity == LogVerbosity_Log) ? (char*)"" : LogVerbosityName(verbosity);
	char *separator = verbosity_name[0] ? (char*)": " : (char*)"";
	u32 console_length = TextFormat(console, sizeof(console), "[%s] %s%s%s\n", LogCategoryDesc(category)->name,
	                                verbosity_name, separator, text);
	PlatformConsoleWrite(console, console_length);
}

global_f u32
LogLinesWritten()
{
	return (u32)PlatformAtomicLoad(&g_log.written);
}

global_f b32
LogReadLine(u32 number, log_line_t *out)
{
	log_line_t *line = &g_log.lines[number % LOG_LINES_MAX];
	s32 sequence = (s32)(number + 1);
	if(PlatformAtomicLoad(&line->sequence) != sequence)
	{
		return false;
	}
	out->sequence = sequence;
	out->category = line->category;
	out->verbosity = line->verbosity;
	out->length = line->length;
	bytes_copy(out->text, line->text, LOG_LINE_MAX);
	// Written over while it was being copied: what was copied is a mix.
	return PlatformAtomicLoad(&line->sequence) == sequence;
}
