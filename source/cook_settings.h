/* date = December 23rd 2026 */

/* What goes in the cooked game (cook.h): chosen in Settings > Cook, kept in data/cook.config. Only what is marked is cooked, and nothing
 * is added on its own: what is not in the cook does not exist for the game. The same answer (CookIsMarked) for the panel, for the cook
 * and for Play cooked.
 *
 * Kept as rules, not as a list of everything: a folder ("../data/textures/") or a file, in or out. The most precise one decides, so a new
 * asset does as its folder says. */

#define COOK_SETTINGS_FILE "cook.config" // in AssetsDir()
#define COOK_RULES_MAX 256

MY_STRUCT()
struct cook_rule_t
{
	MY_PROPERTY()
	name_t path; // a folder ends in '/'

	MY_PROPERTY()
	bool b_cooked;
};

MY_STRUCT()
struct cook_settings_t
{
	MY_PROPERTY()
	cook_rule_t rules[COOK_RULES_MAX]; // up to the first one without a path

	name_t start_level; // the path of the first level (game.start_level): always in. Not of this file, the configuration says it
};

#if WITH_EDITOR

/** data/cook.config, and the start level of the configuration. Without the file: everything but the assets called test_*. False (error,
 * SERIALIZER_ERROR_MAX chars, says why) if the file is wrong: then nothing is marked. */
global_f b32
CookSettingsLoad(cook_settings_t *settings, engine_shared_data_t *shared_data, char *path, char *error);

global_f b32
CookSettingsSave(cook_settings_t *settings, char *path);

/** Whether this asset, or a folder as a whole (its path ends in '/'), is marked. */
global_f b32
CookIsMarked(cook_settings_t *settings, char *path);

/** Marks or unmarks an asset, or a folder with all it has. False if there is no room for another rule: it stays as it was. */
global_f b32
CookMark(cook_settings_t *settings, name_t path, b32 b_cooked);

/** The content filter of Play cooked (ContentSetFilter): user is the cook_settings_t. Only assets and levels are looked at. */
global_f b32
CookContentFilter(void *user, char *path);

#endif // WITH_EDITOR
