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

/* The most detailed verbosity each category writes, only of those that do not write up to Log. */
struct log_category_verbosity_t
{
	u32 category;
	u32 max_verbosity; // enum_log_verbosity
};

static const log_category_verbosity_t k_log_category_verbosities[] =
{
	{ LogInput,       LogVerbosity_Log }, // Verbose: every key
	{ LogStringTable, LogVerbosity_Log }, // Verbose: every new string
	{ LogMesh,        LogVerbosity_Log }, // Verbose: what each .obj has
};

global_f char*
LogCategoryName(u32 category)
{
	if(category >= LogCategory_EngineNum)
	{
		category = LogEngine;
	}
	return ReflectionFindType(MetaType_enum_log_category_engine)->members[category].name; // LogEngine is called "LogEngine"
}

internal_f u32
LogCategoryMaxVerbosity(u32 category)
{
	for(u32 idx = 0;
		idx < ArrayCount(k_log_category_verbosities);
		++idx)
	{
		if(k_log_category_verbosities[idx].category == category)
		{
			return k_log_category_verbosities[idx].max_verbosity;
		}
	}
	return LogVerbosity_Log;
}

global_f char*
LogVerbosityName(u32 verbosity)
{
	return (verbosity < LogVerbosity_Num) ? k_log_verbosity_names[verbosity] : (char*)"?";
}

global_f b32
LogIsEnabled(u32 category, u32 verbosity)
{
	return verbosity <= LogCategoryMaxVerbosity(category);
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

global_f u32
LogFormatLine(u32 category, u32 verbosity, char *text, char *dest, u32 capacity)
{
	char *verbosity_name = (verbosity == LogVerbosity_Log) ? (char*)"" : LogVerbosityName(verbosity);
	char *separator = verbosity_name[0] ? (char*)": " : (char*)"";
	return text_format(dest, capacity, "[%s] %s%s%s", LogCategoryName(category), verbosity_name, separator, text);
}

/** "12:03:04.512 [LogEditor] Warning: text", in one write: the lines of two threads do not mix. */
internal_f void
LogFileLine(u32 category, u32 verbosity, char *text)
{
	char line[LOG_TEXT_MAX + LOG_PREFIX_MAX + 32];
	platform_clock_t clock = PlatformClock();
	u32 length = text_format(line, sizeof(line), "%02u:%02u:%02u.%03u ", clock.hour, clock.minute, clock.second,
	                         clock.millisecond);
	length += LogFormatLine(category, verbosity, text, line + length, sizeof(line) - length - (sizeof(PLATFORM_LINE_END) - 1));
	for(u32 idx = 0;
		idx < sizeof(PLATFORM_LINE_END) - 1;
		++idx)
	{
		line[length++] = PLATFORM_LINE_END[idx];
	}
	PlatformAppendFileWrite(&g_log.file, line, length);
}

global_f b32
LogOpenFile(char *path)
{
	char folder[PLATFORM_MAX_PATH];
	char previous[PLATFORM_MAX_PATH];
	u32 length = cstr_size(path);
	if((length == 0) || (length + sizeof("_prev") > PLATFORM_MAX_PATH))
	{
		LOG(LogEngine, Warning, "The log has no file: its path is empty or too long");
		return false;
	}

	// Where the folder ends and the extension starts.
	u32 folder_length = 0;
	u32 name_length = length;
	for(u32 idx = 0;
		idx < length;
		++idx)
	{
		if((path[idx] == '/') || (path[idx] == '\\'))
		{
			folder_length = idx;
			name_length = length;
		}
		else if(path[idx] == '.')
		{
			name_length = idx;
		}
	}
	if(folder_length > 0)
	{
		bytes_copy(folder, path, folder_length);
		folder[folder_length] = 0;
		PlatformCreateDirectory(folder);
	}
	text_format(previous, sizeof(previous), "%.*s_prev%s", (s32)name_length, path, path + name_length);
	PlatformRenameFile(path, previous); // there may not be one

	platform_append_file_t file;
	if(!PlatformAppendFileOpen(path, &file))
	{
		LOG(LogEngine, Warning, "The log has no file: %s cannot be opened (another one running?)", path);
		return false;
	}

	// What was logged before: with the time of now, which is milliseconds later.
	LogCloseFile();
	g_log.file = file;
	u32 end = LogLinesWritten();
	u32 begin = (end > LOG_LINES_MAX) ? (end - LOG_LINES_MAX) : 0;
	for(u32 number = begin;
		number < end;
		++number)
	{
		log_line_t line;
		if(LogReadLine(number, &line))
		{
			LogFileLine(line.category, line.verbosity, line.text);
		}
	}
	return true;
}

global_f void
LogCloseFile()
{
	PlatformAppendFileClose(&g_log.file);
}

global_f void
LogWrite(u32 category, u32 verbosity, char *format, ...)
{
	char text[LOG_TEXT_MAX];
	va_list args;
	va_start(args, format);
	u32 length = text_format_args(text, sizeof(text), format, args);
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
			if(g_log.file.handle)
			{
				char letter = text[end];
				text[end] = 0;
				LogFileLine(category, verbosity, &text[start]);
				text[end] = letter;
			}
		}
		start = at + 1;
	}

	// The console, in one write so the lines of two threads do not mix: "[LogEditor] Warning: text".
	char console[LOG_TEXT_MAX + LOG_PREFIX_MAX + 1];
	u32 console_length = LogFormatLine(category, verbosity, text, console, sizeof(console) - 1);
	console[console_length++] = '\n';
	console_write(console, console_length);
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
