/* date = December 20th 2026 */

/* One copy of what a DLL declared, in the engine's memory. */
struct game_module_data_table_t
{
	component_type_desc_t components[GAME_TYPES_MAX];           // by number - GAME_TYPE_FIRST; type 0 = no component
	u8 defaults[GAME_TYPES_MAX][MAX_COMPONENT_SIZE];            // each component's default values
	u32 component_order[GAME_TYPES_MAX];                        // the slots in use, in number order
	u32 component_count;
	type_definition types[GAME_MODULE_DATA_REFLECTION_MAX];           // its own types: engine number MetaType_num + idx
	u32 type_count;
	char *game_mode_names[GAME_MODE_TYPES_MAX];                 // by number, 0 = no such mode
	u32 game_mode_order[GAME_MODE_TYPES_MAX];                   // their numbers, in the order the game listed them
	u32 game_mode_count;
	u32 game_mode_default;
	asset_type_desc_t asset_types[GAME_TYPES_MAX];              // by number - GAME_TYPE_FIRST; asset_type 0 = no class
	u32 asset_type_order[GAME_TYPES_MAX];                       // the slots in use, in number order
	u32 asset_type_count;
	arena_t text;                                               // names and member lists
	u64 fingerprint;
};

struct game_module_data_registry_t
{
	game_module_data_table_t *tables[2];
	u32 current;   // the one in use; the other one is read into
	b32 b_pending; // the other one has types that are not in use yet
};

global game_module_data_registry_t g_game_module_data;

/* A game component is only data: nothing to show again when the editor changes it. Not 0: 0 would make it read only. */
internal_f void
GameComponentChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
}

internal_f game_module_data_table_t*
GameModuleDataCurrent()
{
	return g_game_module_data.tables[g_game_module_data.current];
}

internal_f void
GameModuleDataTableEmpty(game_module_data_table_t *table)
{
	bytes_set(table->components, 0, sizeof(table->components));
	table->component_count = 0;
	table->type_count = 0;
	bytes_set(table->game_mode_names, 0, sizeof(table->game_mode_names));
	table->game_mode_count = 0;
	table->game_mode_default = 0;
	bytes_set(table->asset_types, 0, sizeof(table->asset_types));
	table->asset_type_count = 0;
	table->fingerprint = 0;
	reset_arena(&table->text);
}

global_f b32
GameModuleDataInit(arena_t *memory)
{
	g_game_module_data = {};
	u64 table_size = sizeof(game_module_data_table_t) + GAME_MODULE_DATA_TEXT_SIZE;
	if(!memory || (memory->used + 2 * table_size > memory->size))
	{
		LOG(LogGameModule, Error, "No memory for the game's types: %llu bytes needed", 2 * table_size);
		return false;
	}
	for(u32 idx = 0;
		idx < ArrayCount(g_game_module_data.tables);
		++idx)
	{
		game_module_data_table_t *table = push_struct_zeroed(memory, game_module_data_table_t);
		table->text.data = (u8*)push_size(memory, GAME_MODULE_DATA_TEXT_SIZE);
		table->text.size = GAME_MODULE_DATA_TEXT_SIZE;
		g_game_module_data.tables[idx] = table;
	}
	return true;
}

/* FNV-1a, 64 bits: the fingerprint of what a DLL declared. */
internal_f u64
GameModuleDataHash(u64 hash, void *data, u32 size)
{
	u8 *bytes = (u8*)data;
	for(u32 idx = 0;
		idx < size;
		++idx)
	{
		hash ^= bytes[idx];
		hash *= 1099511628211ull;
	}
	return hash;
}

internal_f u64
GameModuleDataHashText(u64 hash, char *text)
{
	return GameModuleDataHash(hash, text, cstr_size(text) + 1); // with its 0: "ab" + "c" is not "a" + "bc"
}

internal_f char*
GameModuleDataCopyText(game_module_data_table_t *table, char *text)
{
	u32 size = cstr_size(text) + 1;
	if(table->text.used + size > table->text.size)
	{
		return 0;
	}
	char *copy = (char*)push_size(&table->text, size);
	bytes_copy(copy, text, size);
	return copy;
}

/* The engine's own type with that name, MetaType_none if it has none. */
internal_f u32
GameModuleDataEngineTypeByName(char *name)
{
	for(u32 idx = 1;
		idx < (ArrayCount(all_type_definitions));
		++idx)
	{
		if(all_type_definitions[idx] && cstr_compare(all_type_definitions[idx]->name, name))
		{
			return idx;
		}
	}
	return MetaType_none;
}

/* A type by its engine number, in the engine's table or in this one. */
internal_f type_definition*
GameModuleDataTableType(game_module_data_table_t *table, u32 meta_type)
{
	if(meta_type < MetaType_num)
	{
		return (type_definition*)get_type_definition(all_type_definitions, ArrayCount(all_type_definitions), meta_type);
	}
	u32 idx = meta_type - MetaType_num;
	return (idx < table->type_count) ? &table->types[idx] : 0;
}

/* A game mode of this table by name, 0 if there is none. */
internal_f u32
GameModuleDataFindGameModeIn(game_module_data_table_t *table, char *name, u32 length)
{
	for(u32 idx = 0;
		idx < table->game_mode_count;
		++idx)
	{
		char *candidate = table->game_mode_names[table->game_mode_order[idx]];
		if((cstr_size(candidate) == length) && bytes_compare(candidate, name, length))
		{
			return table->game_mode_order[idx];
		}
	}
	return 0;
}

/* True if the struct has a list (MY_PROPERTY(count=...)), its own or inside a struct it has (not through a pointer). By the types of this
 * table: they are not in use yet. A component cannot: actors are copied member by member (duplicate, LevelCapture, undo), and two of
 * them would share one list's memory. */
internal_f b32
GameModuleDataTypeHasLists(game_module_data_table_t *table, type_definition *type)
{
	// Its own.
	if(SerializerTypeHasOwnLists(type))
	{
		return true;
	}

	// The structs it has inside.
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		member_definition *member = (member_definition*)&type->members[idx];
		type_definition *member_type = (member->flags & MemberFlag_IsPointer) ? 0 : GameModuleDataTableType(table, member->meta_type);
		if(member_type && (member_type->flags & TypeFlag_IsStruct) && GameModuleDataTypeHasLists(table, member_type))
		{
			return true;
		}
	}
	return false;
}

/* Logs what is wrong with this DLL's types and leaves the table empty. Always false. */
internal_f b32
GameModuleDataFail(game_module_data_table_t *table, char *path, char *what, char *name)
{
	LOG(LogGameModule, Error, "%s: its types are not valid, %s (%s)", path, what, name ? name : (char*)"");
	GameModuleDataTableEmpty(table);
	g_game_module_data.b_pending = false;
	return false;
}

/* Its reflected types, copied into the table: the engine's number of each one in engine_type_of (the engine's own type when it has one
 * with that name, a new one after the engine's if not), their members naming types by the engine's numbers. Into the fingerprint. */
internal_f b32
GameModuleDataReadReflection(game_module_data_table_t *table, game_module_data_t *theirs, u32 *engine_type_of, char *path,
                             u64 *fingerprint)
{
	if(theirs->reflection_count > GAME_MODULE_DATA_REFLECTION_MAX)
	{
		return GameModuleDataFail(table, path, "too many reflected types (GAME_MODULE_DATA_REFLECTION_MAX)", 0);
	}

	// Their numbers -> the engine's: the engine's own type when it has one with that name, a new one after the engine's if not.
	for(u32 idx = 1;
		idx < theirs->reflection_count;
		++idx)
	{
		type_definition *type = theirs->reflection[idx];
		if(!type || !type->name)
		{
			return GameModuleDataFail(table, path, "a reflected type has no definition", 0);
		}
		u32 engine_type = GameModuleDataEngineTypeByName(type->name);
		if(engine_type != MetaType_none)
		{
			if(all_type_definitions[engine_type]->size != type->size)
			{
				return GameModuleDataFail(table, path, "a type the engine has too is of another size", type->name);
			}
			engine_type_of[idx] = engine_type;
		}
		else
		{
			engine_type_of[idx] = MetaType_num + table->type_count;
			++table->type_count;
		}
	}

	// The new ones, copied: their members name types by the engine's numbers.
	for(u32 idx = 1;
		idx < theirs->reflection_count;
		++idx)
	{
		if(engine_type_of[idx] < MetaType_num)
		{
			continue;
		}
		type_definition *type = theirs->reflection[idx];
		type_definition *copy = &table->types[engine_type_of[idx] - MetaType_num];
		*copy = {};
		copy->name = GameModuleDataCopyText(table, type->name);
		copy->size = type->size;
		copy->flags = type->flags & ~TypeFlag_HasCustomPrinter; // its printer is code of the DLL
		copy->member_count = type->member_count;
		u32 members_size = type->member_count * sizeof(member_definition);
		if(!copy->name || (table->text.used + members_size > table->text.size))
		{
			return GameModuleDataFail(table, path, "their names do not fit (GAME_MODULE_DATA_TEXT_SIZE)", type->name);
		}
		member_definition *members = (member_definition*)push_size(&table->text, members_size);
		*fingerprint = GameModuleDataHashText(*fingerprint, type->name);
		*fingerprint = GameModuleDataHash(*fingerprint, &type->size, sizeof(type->size));
		*fingerprint = GameModuleDataHash(*fingerprint, &copy->flags, sizeof(copy->flags));
		for(u32 member_idx = 0;
			member_idx < type->member_count;
			++member_idx)
		{
			member_definition *member = (member_definition*)&type->members[member_idx];
			if(member->meta_type >= theirs->reflection_count)
			{
				return GameModuleDataFail(table, path, "a member names a type that is not there", member->name);
			}
			members[member_idx] = *member;
			members[member_idx].name = GameModuleDataCopyText(table, member->name);
			members[member_idx].meta_type = engine_type_of[member->meta_type];
			if(!members[member_idx].name)
			{
				return GameModuleDataFail(table, path, "their names do not fit (GAME_MODULE_DATA_TEXT_SIZE)", member->name);
			}
			// By the name of its type, not its number: the numbers of the new ones depend on their order.
			type_definition *member_type = theirs->reflection[member->meta_type];
			*fingerprint = GameModuleDataHashText(*fingerprint, member->name);
			*fingerprint = GameModuleDataHashText(*fingerprint, member_type ? member_type->name : (char*)"");
			*fingerprint = GameModuleDataHash(*fingerprint, &member->offset, sizeof(member->offset));
			*fingerprint = GameModuleDataHash(*fingerprint, &member->flags, sizeof(member->flags));
			*fingerprint = GameModuleDataHash(*fingerprint, &member->count_offset, sizeof(member->count_offset));
		}
		copy->members = members;
	}

	// Each list of the new types, a pointer with its count (MY_PROPERTY(count=...)): its reflection may be written by hand.
	for(u32 idx = 0;
		idx < table->type_count;
		++idx)
	{
		char *bad_member = 0;
		if(!SerializerTypeListsAreValid(&table->types[idx], &bad_member))
		{
			return GameModuleDataFail(table, path, "a list is not a pointer with a u32 count of its struct (MY_PROPERTY(count=...))",
			                     bad_member);
		}
	}
	return true;
}

/* What every type it declares must be, whatever its kind: a name, a number of its own range not taken, a word in the files that is
 * not taken (by another of its types or one of the engine's), a struct of its reflection. */
internal_f b32
GameModuleDataCheckType(game_module_data_table_t *table, game_module_data_t *theirs, game_type_desc_t *desc, b32 *id_taken, char *path)
{
	// A name and a kind the engine knows.
	if(!desc->name || !desc->name[0])
	{
		return GameModuleDataFail(table, path, "a type has no name", 0);
	}
	if((desc->kind <= GameTypeKind_None) || (desc->kind >= GameTypeKind_Num))
	{
		return GameModuleDataFail(table, path, "a type of no known kind", desc->name);
	}

	// Its number, in the game's range and its own.
	if((desc->id < GAME_TYPE_FIRST) || (desc->id >= GAME_TYPE_FIRST + GAME_TYPES_MAX))
	{
		return GameModuleDataFail(table, path, "a type is out of the game's numbers (GAME_TYPE_FIRST)", desc->name);
	}
	if(id_taken[desc->id - GAME_TYPE_FIRST])
	{
		return GameModuleDataFail(table, path, "two types have the same number", desc->name);
	}

	// Its word: not one of the engine's components or classes of asset...
	component_type_desc_t *engine_component = ComponentFindTypeByName(desc->name, cstr_size(desc->name));
	if(engine_component && (engine_component->type < GAME_TYPE_FIRST))
	{
		return GameModuleDataFail(table, path, "a type has the name of one of the engine's components", desc->name);
	}
	for(u32 asset_type = AssetType_None + 1;
		asset_type < AssetType_Num;
		++asset_type)
	{
		char *engine_name = AssetTypeDesc(asset_type)->file_name;
		if(engine_name && cstr_compare(engine_name, desc->name))
		{
			return GameModuleDataFail(table, path, "a type has the name of one of the engine's classes of asset", desc->name);
		}
	}

	// ... nor another of its own.
	for(u32 slot = 0;
		slot < GAME_TYPES_MAX;
		++slot)
	{
		b32 b_component_named = (table->components[slot].type != ComponentType_None) && cstr_compare(table->components[slot].name, desc->name);
		b32 b_asset_named = (table->asset_types[slot].asset_type != AssetType_None) && cstr_compare(table->asset_types[slot].file_name, desc->name);
		if(b_component_named || b_asset_named)
		{
			return GameModuleDataFail(table, path, "two types have the same name", desc->name);
		}
	}

	// Its struct, in its reflection.
	if((desc->meta_type == MetaType_none) || (desc->meta_type >= theirs->reflection_count))
	{
		return GameModuleDataFail(table, path, "a type's struct is not in its reflection", desc->name);
	}
	return true;
}

/* A type whose data lives in an actor: a component, behaving like the engine's to the level files, the serializer and the editor. */
internal_f b32
GameModuleDataAddComponentType(game_module_data_table_t *table, game_type_desc_t *desc, u32 meta_type, type_definition *type, char *path)
{
	// A struct that fits in a component slot, with its default values and no list.
	if(!type || !(type->flags & TypeFlag_IsStruct))
	{
		return GameModuleDataFail(table, path, "a component's reflection is not a struct", desc->name);
	}
	if((type->size == 0) || (type->size > MAX_COMPONENT_SIZE))
	{
		return GameModuleDataFail(table, path, "a component does not fit in a component slot (MAX_COMPONENT_SIZE)", desc->name);
	}
	if(!desc->defaults)
	{
		return GameModuleDataFail(table, path, "a component has no default values", desc->name);
	}
	if(GameModuleDataTypeHasLists(table, type))
	{
		return GameModuleDataFail(table, path, "a component cannot have lists (MY_PROPERTY(count=...)): actors are copied member by member",
		                          desc->name);
	}

	// Into its slot, its default values copied: the DLL can go.
	u32 slot = desc->id - GAME_TYPE_FIRST;
	component_type_desc_t *component = &table->components[slot];
	*component = {};
	component->type = (u8)desc->id;
	component->name = GameModuleDataCopyText(table, desc->name);
	if(!component->name)
	{
		return GameModuleDataFail(table, path, "their names do not fit (GAME_MODULE_DATA_TEXT_SIZE)", desc->name);
	}
	component->meta_type = meta_type;
	component->size = type->size;
	component->on_changed = GameComponentChanged;
	bytes_copy(table->defaults[slot], desc->defaults, type->size);
	component->defaults = table->defaults[slot];
	return true;
}

/* A type whose data lives in its own file: a class of asset, like the engine's reflected ones (Texture, Mesh): a row of asset_type_desc_t
 * the registry, the reader and the editor use without knowing it is the game's. */
internal_f b32
GameModuleDataAddAssetType(game_module_data_table_t *table, game_type_desc_t *desc, u32 meta_type, type_definition *type, char *path)
{
	if(!type || !(type->flags & TypeFlag_IsStruct))
	{
		return GameModuleDataFail(table, path, "a class of asset's reflection is not a struct", desc->name);
	}

	// Its row: its word is its category too.
	asset_type_desc_t *asset_type_desc = &table->asset_types[desc->id - GAME_TYPE_FIRST];
	*asset_type_desc = {};
	asset_type_desc->asset_type = desc->id;
	asset_type_desc->name = GameModuleDataCopyText(table, desc->name);
	asset_type_desc->file_name = asset_type_desc->name;
	asset_type_desc->meta_type = meta_type;
	if(!asset_type_desc->name)
	{
		return GameModuleDataFail(table, path, "their names do not fit (GAME_MODULE_DATA_TEXT_SIZE)", desc->name);
	}

	// Its default values, copied with their lists empty: a list's memory would be the DLL's.
	if(desc->defaults)
	{
		if(table->text.used + type->size > table->text.size)
		{
			return GameModuleDataFail(table, path, "its default values do not fit (GAME_MODULE_DATA_TEXT_SIZE)", desc->name);
		}
		u8 *defaults = (u8*)push_size(&table->text, type->size);
		bytes_copy(defaults, desc->defaults, type->size);
		for(u32 idx = 0;
			idx < type->member_count;
			++idx)
		{
			member_definition *member = (member_definition*)&type->members[idx];
			if(member->flags & MemberFlag_HasCount)
			{
				*(u8**)(defaults + member->offset) = 0;
				*(u32*)(defaults + member->count_offset) = 0;
			}
		}
		asset_type_desc->defaults = defaults;
	}
	return true;
}

typedef b32 game_type_add_t(game_module_data_table_t *table, game_type_desc_t *desc, u32 meta_type, type_definition *type, char *path);

/* Where each kind of type goes. */
struct game_type_kind_desc_t
{
	u32 kind;
	char *name; // for people
	game_type_add_t *add;
};

static const game_type_kind_desc_t k_game_type_kinds[] =
{
	{ GameTypeKind_None,      "none",      0                              },
	{ GameTypeKind_Component, "component", GameModuleDataAddComponentType },
	{ GameTypeKind_Asset,     "asset",     GameModuleDataAddAssetType     },
};
static_assert((ArrayCount(k_game_type_kinds)) == GameTypeKind_Num, "One row per kind of game type, in enum order");

/* Its components and its classes of asset, listed in number order whatever order the DLL declared them in; into the fingerprint. */
internal_f void
GameModuleDataOrderTypes(game_module_data_table_t *table, u64 *fingerprint)
{
	for(u32 slot = 0;
		slot < GAME_TYPES_MAX;
		++slot)
	{
		// A component: its number, name, struct, size and default values.
		component_type_desc_t *component = &table->components[slot];
		if(component->type != ComponentType_None)
		{
			table->component_order[table->component_count++] = slot;
			type_definition *type = GameModuleDataTableType(table, component->meta_type);
			*fingerprint = GameModuleDataHash(*fingerprint, &component->type, sizeof(component->type));
			*fingerprint = GameModuleDataHashText(*fingerprint, component->name);
			*fingerprint = GameModuleDataHashText(*fingerprint, type->name);
			*fingerprint = GameModuleDataHash(*fingerprint, &component->size, sizeof(component->size));
			*fingerprint = GameModuleDataHash(*fingerprint, component->defaults, component->size);
		}

		// A class of asset: its number, name, struct and default values.
		asset_type_desc_t *asset_type_desc = &table->asset_types[slot];
		if(asset_type_desc->asset_type != AssetType_None)
		{
			table->asset_type_order[table->asset_type_count++] = slot;
			type_definition *type = GameModuleDataTableType(table, asset_type_desc->meta_type);
			*fingerprint = GameModuleDataHash(*fingerprint, &asset_type_desc->asset_type, sizeof(asset_type_desc->asset_type));
			*fingerprint = GameModuleDataHashText(*fingerprint, asset_type_desc->name);
			*fingerprint = GameModuleDataHashText(*fingerprint, type->name);
			if(asset_type_desc->defaults)
			{
				*fingerprint = GameModuleDataHash(*fingerprint, asset_type_desc->defaults, type->size);
			}
		}
	}
}

/* Its game modes: by number and name (what a level says). They do not count in the fingerprint: nothing in memory has their shape. */
internal_f b32
GameModuleDataReadGameModes(game_module_data_table_t *table, game_module_data_t *theirs, char *path)
{
	for(u32 idx = 0;
		idx < theirs->game_mode_count;
		++idx)
	{
		game_mode_type_desc_t *desc = &theirs->game_modes[idx];
		if(!desc->name || !desc->name[0])
		{
			return GameModuleDataFail(table, path, "a game mode has no name", 0);
		}
		if((desc->type == 0) || (desc->type >= GAME_MODE_TYPES_MAX))
		{
			return GameModuleDataFail(table, path, "a game mode is out of its numbers (1 .. GAME_MODE_TYPES_MAX - 1)", desc->name);
		}
		if(table->game_mode_names[desc->type])
		{
			return GameModuleDataFail(table, path, "two game modes have the same number", desc->name);
		}
		if(GameModuleDataFindGameModeIn(table, desc->name, cstr_size(desc->name)))
		{
			return GameModuleDataFail(table, path, "two game modes have the same name", desc->name);
		}
		table->game_mode_names[desc->type] = GameModuleDataCopyText(table, desc->name);
		if(!table->game_mode_names[desc->type])
		{
			return GameModuleDataFail(table, path, "their names do not fit (GAME_MODULE_DATA_TEXT_SIZE)", desc->name);
		}
		table->game_mode_order[table->game_mode_count++] = desc->type;
	}
	if((theirs->game_mode_count > 0) &&
	   ((theirs->game_mode_default >= GAME_MODE_TYPES_MAX) || !table->game_mode_names[theirs->game_mode_default]))
	{
		return GameModuleDataFail(table, path, "its default game mode is not one of its game modes", 0);
	}
	table->game_mode_default = theirs->game_mode_default;
	return true;
}

global_f b32
GameModuleDataRead(game_module_data_t *theirs, char *path)
{
	game_module_data_table_t *table = g_game_module_data.tables[1 - g_game_module_data.current];
	if(!table)
	{
		LOG(LogGameModule, Error, "%s: the game's types have no memory (GameModuleDataInit)", path);
		return false;
	}
	GameModuleDataTableEmpty(table);
	g_game_module_data.b_pending = false;

	// Its reflection first: its types name their structs by its numbers.
	u32 engine_type_of[GAME_MODULE_DATA_REFLECTION_MAX] = {};
	u64 fingerprint = 14695981039346656037ull;
	if(!GameModuleDataReadReflection(table, theirs, engine_type_of, path, &fingerprint))
	{
		return false;
	}

	// Each of its types, checked, into the table of its kind.
	b32 id_taken[GAME_TYPES_MAX] = {};
	for(u32 idx = 0;
		idx < theirs->type_count;
		++idx)
	{
		game_type_desc_t *desc = &theirs->types[idx];
		if(!GameModuleDataCheckType(table, theirs, desc, id_taken, path))
		{
			return false;
		}
		u32 meta_type = engine_type_of[desc->meta_type];
		if(!k_game_type_kinds[desc->kind].add(table, desc, meta_type, GameModuleDataTableType(table, meta_type), path))
		{
			return false;
		}
		id_taken[desc->id - GAME_TYPE_FIRST] = true;
	}
	GameModuleDataOrderTypes(table, &fingerprint);

	// Its game modes.
	if(!GameModuleDataReadGameModes(table, theirs, path))
	{
		return false;
	}

	table->fingerprint = fingerprint;
	g_game_module_data.b_pending = true;
	return true;
}

global_f b32
GameModuleDataHasPending()
{
	return g_game_module_data.b_pending;
}

global_f b32
GameModuleDataPendingIsSame()
{
	if(!g_game_module_data.b_pending)
	{
		return true;
	}
	return g_game_module_data.tables[1 - g_game_module_data.current]->fingerprint == GameModuleDataCurrent()->fingerprint;
}

global_f void
GameModuleDataApplyPending()
{
	if(!g_game_module_data.b_pending)
	{
		return;
	}
	g_game_module_data.current = 1 - g_game_module_data.current;
	g_game_module_data.b_pending = false;
	LOG(LogGameModule, Log, "The game's types are in use: %u components, %u classes of asset, %u types of its own",
	    GameModuleDataCurrent()->component_count, GameModuleDataCurrent()->asset_type_count, GameModuleDataCurrent()->type_count);
}

global_f void
GameModuleDataClear()
{
	for(u32 idx = 0;
		idx < ArrayCount(g_game_module_data.tables);
		++idx)
	{
		if(g_game_module_data.tables[idx])
		{
			GameModuleDataTableEmpty(g_game_module_data.tables[idx]);
		}
	}
	g_game_module_data.b_pending = false;
}

global_f type_definition*
GameModuleDataFindType(u32 meta_type)
{
	game_module_data_table_t *table = GameModuleDataCurrent();
	if(!table || (meta_type < MetaType_num))
	{
		return 0;
	}
	return GameModuleDataTableType(table, meta_type);
}

global_f u32
GameModuleDataFindTypeByName(char *name)
{
	game_module_data_table_t *table = GameModuleDataCurrent();
	for(u32 idx = 0;
		table && name && (idx < table->type_count);
		++idx)
	{
		if(table->types[idx].name && cstr_compare(table->types[idx].name, name))
		{
			return MetaType_num + idx;
		}
	}
	return MetaType_none;
}

global_f component_type_desc_t*
GameModuleDataFindComponent(u32 type)
{
	game_module_data_table_t *table = GameModuleDataCurrent();
	if(!table || (type < GAME_TYPE_FIRST) || (type >= GAME_TYPE_FIRST + GAME_TYPES_MAX))
	{
		return 0;
	}
	component_type_desc_t *component = &table->components[type - GAME_TYPE_FIRST];
	return (component->type != ComponentType_None) ? component : 0;
}

global_f component_type_desc_t*
GameModuleDataFindComponentByName(char *name, u32 length)
{
	game_module_data_table_t *table = GameModuleDataCurrent();
	if(!table)
	{
		return 0;
	}
	for(u32 idx = 0;
		idx < table->component_count;
		++idx)
	{
		component_type_desc_t *component = &table->components[table->component_order[idx]];
		if((cstr_size(component->name) == length) && bytes_compare(component->name, name, length))
		{
			return component;
		}
	}
	return 0;
}

global_f u32
GameModuleDataComponentCount()
{
	game_module_data_table_t *table = GameModuleDataCurrent();
	return table ? table->component_count : 0;
}

global_f component_type_desc_t*
GameModuleDataComponentAt(u32 idx)
{
	game_module_data_table_t *table = GameModuleDataCurrent();
	if(!table || (idx >= table->component_count))
	{
		return 0;
	}
	return &table->components[table->component_order[idx]];
}

global_f char*
GameModuleDataGameModeName(u32 type)
{
	game_module_data_table_t *table = GameModuleDataCurrent();
	if(!table || (type >= GAME_MODE_TYPES_MAX))
	{
		return 0;
	}
	return table->game_mode_names[type];
}

global_f u32
GameModuleDataFindGameModeByName(char *name, u32 length)
{
	game_module_data_table_t *table = GameModuleDataCurrent();
	return table ? GameModuleDataFindGameModeIn(table, name, length) : 0;
}

global_f u32
GameModuleDataGameModeDefault()
{
	game_module_data_table_t *table = GameModuleDataCurrent();
	return table ? table->game_mode_default : 0;
}

global_f u32
GameModuleDataGameModeCount()
{
	game_module_data_table_t *table = GameModuleDataCurrent();
	return table ? table->game_mode_count : 0;
}

global_f u32
GameModuleDataGameModeAt(u32 idx)
{
	game_module_data_table_t *table = GameModuleDataCurrent();
	if(!table || (idx >= table->game_mode_count))
	{
		return 0;
	}
	return table->game_mode_order[idx];
}

global_f asset_type_desc_t*
GameModuleDataFindAssetType(u32 type)
{
	game_module_data_table_t *table = GameModuleDataCurrent();
	if(!table || (type < GAME_TYPE_FIRST) || (type >= GAME_TYPE_FIRST + GAME_TYPES_MAX))
	{
		return 0;
	}
	asset_type_desc_t *asset_type_desc = &table->asset_types[type - GAME_TYPE_FIRST];
	return (asset_type_desc->asset_type != AssetType_None) ? asset_type_desc : 0;
}

global_f u32
GameModuleDataAssetTypeCount()
{
	game_module_data_table_t *table = GameModuleDataCurrent();
	return table ? table->asset_type_count : 0;
}

global_f asset_type_desc_t*
GameModuleDataAssetTypeAt(u32 idx)
{
	game_module_data_table_t *table = GameModuleDataCurrent();
	if(!table || (idx >= table->asset_type_count))
	{
		return 0;
	}
	return &table->asset_types[table->asset_type_order[idx]];
}

global_f u64
GameModuleDataFingerprint()
{
	game_module_data_table_t *table = GameModuleDataCurrent();
	return table ? table->fingerprint : 0;
}
