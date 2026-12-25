/* date = May 16th 2026 9:35 am */


//////////////////////////////////////////////
// String look up for persistent strings memory
//////////////////////////////////////////////

// Different strings at most. Once full, asking for a new one gives 0 (with an error in the log).
#define STRING_TABLE_MAX_STRINGS 4096

struct string_table_t
{
	arena_t *memory;
	
	hash_map_t string_map;
};


struct engine_shared_data_t;

/** A subsystem (subsystem.h): its strings go in memory. shared_data: not used. */
global_f b32
StringTableInit(string_table_t *string_table, arena_t *memory, engine_shared_data_t *shared_data);

/** It in the table, added if it is not there; 0 if the table is full (logged). */
global_f string_t*
StringTableRequestString(string_table_t* string_table, char* string);

/** The name of a text (name.h): it in the table, added if it is not there. "" or 0: NAME_NONE. NAME_NONE too if the table is full
 * (logged). */
MY_GAME_API()
global_f name_t
NameFromText(string_table_t *string_table, char *text);
