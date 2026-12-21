

global_f b32
StringTableInit(string_table_t *string_table, arena_t *memory, engine_shared_data_t *shared_data)
{
	string_table->memory = memory;
	string_table->string_map = HASH_MAP(memory, STRING_TABLE_MAX_STRINGS, u32, string_t, hash_function_u32);
	return true;
}


/* FNV-1a: simple, fast and spreads similar strings ("ab" / "ba", "file1" / "file2") over very
 * different keys. The old key was the sum of the bytes, so any reordering of the same letters collided. */
internal_f u32
StringTableKey(char* string, u32 size)
{
	u8* content = (u8*)string;	
	u32 key = 2166136261u; // FNV offset basis
	
	for(u32 idx = 0; idx < size; ++idx)
	{
		key ^= content[idx];
		key *= 16777619u;  // FNV prime
	}
	
	return key;
}

// Different strings can still share a key (any 32 bit hash can collide), so a found entry is only
// valid if its content matches. On a collision we probe the next key (linear probing).
#define STRING_TABLE_MAX_PROBES 64

/** Looks for the string. Returns it if present, otherwise 0 and the key where it should be added. */
internal_f string_t*
StringTableFind(string_table_t *string_table, char* string, u32 *out_free_key)
{
	u32 key = StringTableKey(string, cstr_size(string));
	
	for(u32 probe = 0; probe < STRING_TABLE_MAX_PROBES; ++probe, ++key)
	{
		string_t *found = 0;
		HASH_MAP_FIND(string_table->string_map, u32, string_t, key, found);
		
		if(!found)
		{
			*out_free_key = key;
			return 0;
		}
		
		if(*found == string)
		{
			return found;
		}
	}
	
	LOG(LogStringTable, Error, "StringTableFind: %u collisions in a row for \"%s\", this should never happen.", STRING_TABLE_MAX_PROBES, string);
	*out_free_key = key;
	return 0;
}

global_f string_t* 
StringTableAddString(string_table_t *string_table, char* string)
{	
	u32 key = 0;
	string_t *existing = StringTableFind(string_table, string, &key);
	if(existing)
	{
		return existing;
	}
	
	string_t* result;
	string_t to_add = STRING_V(string_table->memory, string);
	HASH_MAP_ADD_GET(string_table->string_map, u32, string_t, key, to_add, result);
	
	if(!result)
	{
		LOG(LogStringTable, Error, "The string table is full (STRING_TABLE_MAX_STRINGS %u): \"%s\" is lost",
			STRING_TABLE_MAX_STRINGS, string);
		return 0;
	}
	
	LOG(LogStringTable, Verbose, "Added \"%s\"", string);
	
	return result;
}

global_f string_t*
StringTableRequestString(string_table_t* string_table, char* string)
{	
	u32 key = 0;
	string_t* result = StringTableFind(string_table, string, &key);
	
	// Create a new entry if the string not found
	if(result == 0)
	{
		return StringTableAddString(string_table, string);
	}
	
	return result;
}

global_f name_t
NameFromText(string_table_t *string_table, char *text)
{
	name_t name = {};
	if(!text || !text[0])
	{
		return name;
	}
	name.string = StringTableRequestString(string_table, text);
	return name;
}
