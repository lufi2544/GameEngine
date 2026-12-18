/* date = December 18th 2026 */

/* What a log line is said with: its verbosity and its category. Alone, without the rest of log.h (the ring, the file):
 * game.dll needs these names too (game_api.h, GAME_LOG) and writes through the engine. log.h explains how they are used. */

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
