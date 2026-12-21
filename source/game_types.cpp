/* date = December 20th 2026 */

/* One copy of what a DLL declared, in the engine's memory. */
struct game_types_table_t
{
	component_type_desc_t components[GAME_COMPONENT_TYPES_MAX]; // by number - GAME_COMPONENT_TYPE_FIRST; type 0 = no component
	u8 defaults[GAME_COMPONENT_TYPES_MAX][MAX_COMPONENT_SIZE];  // each one's default values
	u32 component_order[GAME_COMPONENT_TYPES_MAX];              // the slots in use, in number order
	u32 component_count;
	type_definition types[GAME_TYPES_REFLECTION_MAX];           // its own types: engine number MetaType_num + idx
	u32 type_count;
	char *game_mode_names[GAME_MODE_TYPES_MAX];                 // by number, 0 = no such mode
	u32 game_mode_order[GAME_MODE_TYPES_MAX];                   // their numbers, in the order the game listed them
	u32 game_mode_count;
	u32 game_mode_default;
	game_asset_type_t asset_types[GAME_ASSET_TYPES_MAX];        // by number - GAME_ASSET_TYPE_FIRST; type 0 = no class
	u32 asset_type_order[GAME_ASSET_TYPES_MAX];                 // the slots in use, in number order
	u32 asset_type_count;
	arena_t text;                                               // names and member lists
	u64 fingerprint;
};

struct game_types_registry_t
{
	game_types_table_t *tables[2];
	u32 current;   // the one in use; the other one is read into
	b32 b_pending; // the other one has types that are not in use yet
};

global game_types_registry_t g_game_types;

/* A game component is only data: nothing to show again when the editor changes it. Not 0: 0 would make it read only. */
internal_f void
GameComponentChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
}

internal_f game_types_table_t*
GameTypesCurrent()
{
	return g_game_types.tables[g_game_types.current];
}

internal_f void
GameTypesTableEmpty(game_types_table_t *table)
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
GameTypesInit(arena_t *memory)
{
	g_game_types = {};
	u64 table_size = sizeof(game_types_table_t) + GAME_TYPES_TEXT_SIZE;
	if(!memory || (memory->used + 2 * table_size > memory->size))
	{
		LOG(LogGameModule, Error, "No memory for the game's types: %llu bytes needed", 2 * table_size);
		return false;
	}
	for(u32 idx = 0;
		idx < ArrayCount(g_game_types.tables);
		++idx)
	{
		game_types_table_t *table = push_struct_zeroed(memory, game_types_table_t);
		table->text.data = (u8*)push_size(memory, GAME_TYPES_TEXT_SIZE);
		table->text.size = GAME_TYPES_TEXT_SIZE;
		g_game_types.tables[idx] = table;
	}
	return true;
}

/* FNV-1a, 64 bits: the fingerprint of what a DLL declared. */
internal_f u64
GameTypesHash(u64 hash, void *data, u32 size)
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
GameTypesHashText(u64 hash, char *text)
{
	return GameTypesHash(hash, text, cstr_size(text) + 1); // with its 0: "ab" + "c" is not "a" + "bc"
}

internal_f char*
GameTypesCopyText(game_types_table_t *table, char *text)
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
GameTypesEngineTypeByName(char *name)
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
GameTypesTableType(game_types_table_t *table, u32 meta_type)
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
GameTypesFindGameModeIn(game_types_table_t *table, char *name, u32 length)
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

/* Logs what is wrong with this DLL's types and leaves the table empty. Always false. */
internal_f b32
GameTypesFail(game_types_table_t *table, char *path, char *what, char *name)
{
	LOG(LogGameModule, Error, "%s: its types are not valid, %s (%s)", path, what, name ? name : (char*)"");
	GameTypesTableEmpty(table);
	g_game_types.b_pending = false;
	return false;
}

global_f b32
GameTypesRead(game_types_t *theirs, char *path)
{
	game_types_table_t *table = g_game_types.tables[1 - g_game_types.current];
	if(!table)
	{
		LOG(LogGameModule, Error, "%s: the game's types have no memory (GameTypesInit)", path);
		return false;
	}
	GameTypesTableEmpty(table);
	g_game_types.b_pending = false;
	if(theirs->reflection_count > GAME_TYPES_REFLECTION_MAX)
	{
		return GameTypesFail(table, path, "too many reflected types (GAME_TYPES_REFLECTION_MAX)", 0);
	}

	// Their numbers -> the engine's: the engine's own type when it has one with that name, a new one after the engine's if not.
	u32 engine_type_of[GAME_TYPES_REFLECTION_MAX] = {};
	for(u32 idx = 1;
		idx < theirs->reflection_count;
		++idx)
	{
		type_definition *type = theirs->reflection[idx];
		if(!type || !type->name)
		{
			return GameTypesFail(table, path, "a reflected type has no definition", 0);
		}
		u32 engine_type = GameTypesEngineTypeByName(type->name);
		if(engine_type != MetaType_none)
		{
			if(all_type_definitions[engine_type]->size != type->size)
			{
				return GameTypesFail(table, path, "a type the engine has too is of another size", type->name);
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
	u64 fingerprint = 14695981039346656037ull;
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
		copy->name = GameTypesCopyText(table, type->name);
		copy->size = type->size;
		copy->flags = type->flags & ~TypeFlag_HasCustomPrinter; // its printer is code of the DLL
		copy->member_count = type->member_count;
		u32 members_size = type->member_count * sizeof(member_definition);
		if(!copy->name || (table->text.used + members_size > table->text.size))
		{
			return GameTypesFail(table, path, "their names do not fit (GAME_TYPES_TEXT_SIZE)", type->name);
		}
		member_definition *members = (member_definition*)push_size(&table->text, members_size);
		fingerprint = GameTypesHashText(fingerprint, type->name);
		fingerprint = GameTypesHash(fingerprint, &type->size, sizeof(type->size));
		fingerprint = GameTypesHash(fingerprint, &copy->flags, sizeof(copy->flags));
		for(u32 member_idx = 0;
			member_idx < type->member_count;
			++member_idx)
		{
			member_definition *member = (member_definition*)&type->members[member_idx];
			if(member->meta_type >= theirs->reflection_count)
			{
				return GameTypesFail(table, path, "a member names a type that is not there", member->name);
			}
			members[member_idx] = *member;
			members[member_idx].name = GameTypesCopyText(table, member->name);
			members[member_idx].meta_type = engine_type_of[member->meta_type];
			if(!members[member_idx].name)
			{
				return GameTypesFail(table, path, "their names do not fit (GAME_TYPES_TEXT_SIZE)", member->name);
			}
			// By the name of its type, not its number: the numbers of the new ones depend on their order.
			type_definition *member_type = theirs->reflection[member->meta_type];
			fingerprint = GameTypesHashText(fingerprint, member->name);
			fingerprint = GameTypesHashText(fingerprint, member_type ? member_type->name : (char*)"");
			fingerprint = GameTypesHash(fingerprint, &member->offset, sizeof(member->offset));
			fingerprint = GameTypesHash(fingerprint, &member->flags, sizeof(member->flags));
		}
		copy->members = members;
	}

	for(u32 idx = 0;
		idx < theirs->component_count;
		++idx)
	{
		game_component_type_desc_t *desc = &theirs->components[idx];
		if(!desc->name || !desc->name[0])
		{
			return GameTypesFail(table, path, "a component has no name", 0);
		}
		if((desc->type < GAME_COMPONENT_TYPE_FIRST) || (desc->type >= GAME_COMPONENT_TYPE_FIRST + GAME_COMPONENT_TYPES_MAX))
		{
			return GameTypesFail(table, path, "a component is out of the game's numbers (GAME_COMPONENT_TYPE_FIRST)", desc->name);
		}
		u32 slot = desc->type - GAME_COMPONENT_TYPE_FIRST;
		if(table->components[slot].type != ComponentType_None)
		{
			return GameTypesFail(table, path, "two components have the same number", desc->name);
		}
		if((desc->size == 0) || (desc->size > MAX_COMPONENT_SIZE))
		{
			return GameTypesFail(table, path, "a component does not fit in a component slot (MAX_COMPONENT_SIZE)", desc->name);
		}
		if(!desc->defaults)
		{
			return GameTypesFail(table, path, "a component has no default values", desc->name);
		}
		component_type_desc_t *engine_one = ComponentFindTypeByName(desc->name, cstr_size(desc->name));
		if(engine_one && (engine_one->type < GAME_COMPONENT_TYPE_FIRST))
		{
			return GameTypesFail(table, path, "a component has the name of one of the engine's", desc->name);
		}
		for(u32 other = 0;
			other < GAME_COMPONENT_TYPES_MAX;
			++other)
		{
			if((table->components[other].type != ComponentType_None) && cstr_compare(table->components[other].name, desc->name))
			{
				return GameTypesFail(table, path, "two components have the same name", desc->name);
			}
		}
		if((desc->meta_type == MetaType_none) || (desc->meta_type >= theirs->reflection_count))
		{
			return GameTypesFail(table, path, "a component's struct is not in its reflection", desc->name);
		}
		u32 meta_type = engine_type_of[desc->meta_type];
		type_definition *type = GameTypesTableType(table, meta_type);
		if(!type || !(type->flags & TypeFlag_IsStruct) || (type->size != desc->size))
		{
			return GameTypesFail(table, path, "a component's reflection is not a struct of its size", desc->name);
		}

		component_type_desc_t *component = &table->components[slot];
		*component = {};
		component->type = (u8)desc->type;
		component->name = GameTypesCopyText(table, desc->name);
		if(!component->name)
		{
			return GameTypesFail(table, path, "their names do not fit (GAME_TYPES_TEXT_SIZE)", desc->name);
		}
		component->meta_type = meta_type;
		component->size = desc->size;
		component->on_changed = GameComponentChanged;
		bytes_copy(table->defaults[slot], desc->defaults, desc->size);
		component->defaults = table->defaults[slot];
	}

	// In number order, whatever order the DLL listed them in.
	for(u32 slot = 0;
		slot < GAME_COMPONENT_TYPES_MAX;
		++slot)
	{
		component_type_desc_t *component = &table->components[slot];
		if(component->type == ComponentType_None)
		{
			continue;
		}
		table->component_order[table->component_count++] = slot;
		type_definition *type = GameTypesTableType(table, component->meta_type);
		fingerprint = GameTypesHash(fingerprint, &component->type, sizeof(component->type));
		fingerprint = GameTypesHashText(fingerprint, component->name);
		fingerprint = GameTypesHashText(fingerprint, type->name);
		fingerprint = GameTypesHash(fingerprint, &component->size, sizeof(component->size));
		fingerprint = GameTypesHash(fingerprint, component->defaults, component->size);
	}
	// Its game modes: by number and name (what a level says).
	for(u32 idx = 0;
		idx < theirs->game_mode_count;
		++idx)
	{
		game_mode_type_desc_t *desc = &theirs->game_modes[idx];
		if(!desc->name || !desc->name[0])
		{
			return GameTypesFail(table, path, "a game mode has no name", 0);
		}
		if((desc->type == 0) || (desc->type >= GAME_MODE_TYPES_MAX))
		{
			return GameTypesFail(table, path, "a game mode is out of its numbers (1 .. GAME_MODE_TYPES_MAX - 1)", desc->name);
		}
		if(table->game_mode_names[desc->type])
		{
			return GameTypesFail(table, path, "two game modes have the same number", desc->name);
		}
		if(GameTypesFindGameModeIn(table, desc->name, cstr_size(desc->name)))
		{
			return GameTypesFail(table, path, "two game modes have the same name", desc->name);
		}
		table->game_mode_names[desc->type] = GameTypesCopyText(table, desc->name);
		if(!table->game_mode_names[desc->type])
		{
			return GameTypesFail(table, path, "their names do not fit (GAME_TYPES_TEXT_SIZE)", desc->name);
		}
		table->game_mode_order[table->game_mode_count++] = desc->type;
	}
	if((theirs->game_mode_count > 0) &&
	   ((theirs->game_mode_default >= GAME_MODE_TYPES_MAX) || !table->game_mode_names[theirs->game_mode_default]))
	{
		return GameTypesFail(table, path, "its default game mode is not one of its game modes", 0);
	}
	table->game_mode_default = theirs->game_mode_default;

	// Its classes of asset: fixed numbers of their own, and their lists found in the reflection by name.
	for(u32 idx = 0;
		idx < theirs->asset_type_count;
		++idx)
	{
		game_asset_type_desc_t *desc = &theirs->asset_types[idx];
		if(!desc->name || !desc->name[0])
		{
			return GameTypesFail(table, path, "a class of asset has no name", 0);
		}
		if((desc->type < GAME_ASSET_TYPE_FIRST) || (desc->type >= GAME_ASSET_TYPE_FIRST + GAME_ASSET_TYPES_MAX))
		{
			return GameTypesFail(table, path, "a class of asset is out of the game's numbers (GAME_ASSET_TYPE_FIRST)", desc->name);
		}
		game_asset_type_t *asset_type = &table->asset_types[desc->type - GAME_ASSET_TYPE_FIRST];
		if(asset_type->desc.type != AssetType_None)
		{
			return GameTypesFail(table, path, "two classes of asset have the same number", desc->name);
		}
		for(u32 type = AssetType_None + 1;
			type < AssetType_Num;
			++type)
		{
			char *engine_name = AssetTypeDesc(type)->file_name;
			if(engine_name && cstr_compare(engine_name, desc->name))
			{
				return GameTypesFail(table, path, "a class of asset has the name of one of the engine's", desc->name);
			}
		}
		for(u32 other = 0;
			other < GAME_ASSET_TYPES_MAX;
			++other)
		{
			if((table->asset_types[other].desc.type != AssetType_None) && cstr_compare(table->asset_types[other].desc.file_name, desc->name))
			{
				return GameTypesFail(table, path, "two classes of asset have the same name", desc->name);
			}
		}
		if(!desc->folder || !desc->folder[0])
		{
			return GameTypesFail(table, path, "a class of asset has no folder", desc->name);
		}
		if((desc->meta_type == MetaType_none) || (desc->meta_type >= theirs->reflection_count))
		{
			return GameTypesFail(table, path, "a class of asset's struct is not in its reflection", desc->name);
		}
		type_definition *type = GameTypesTableType(table, engine_type_of[desc->meta_type]);
		if(!type || !(type->flags & TypeFlag_IsStruct))
		{
			return GameTypesFail(table, path, "a class of asset's reflection is not a struct", desc->name);
		}
		if(desc->list_count > GAME_ASSET_TYPE_LISTS_MAX)
		{
			return GameTypesFail(table, path, "a class of asset has too many lists (GAME_ASSET_TYPE_LISTS_MAX)", desc->name);
		}

		*asset_type = {};
		asset_type->desc.type = desc->type;
		asset_type->desc.name = GameTypesCopyText(table, desc->name);
		asset_type->desc.file_name = asset_type->desc.name;
		asset_type->desc.meta_type = engine_type_of[desc->meta_type];
		asset_type->folder = GameTypesCopyText(table, desc->folder);
		if(!asset_type->desc.name || !asset_type->folder)
		{
			return GameTypesFail(table, path, "their names do not fit (GAME_TYPES_TEXT_SIZE)", desc->name);
		}
		for(u32 list_idx = 0;
			list_idx < desc->list_count;
			++list_idx)
		{
			game_asset_list_desc_t *list_desc = &desc->lists[list_idx];
			if(!list_desc->member || !list_desc->element_name || !list_desc->element_name[0])
			{
				return GameTypesFail(table, path, "a list of a class of asset has no member or no element name", desc->name);
			}
			// Where it is and that it is a buffer_t: the reflection knows, the game does not say it again.
			member_definition *member = 0;
			for(u32 member_idx = 0;
				member_idx < type->member_count;
				++member_idx)
			{
				if(cstr_compare((char*)type->members[member_idx].name, list_desc->member))
				{
					member = (member_definition*)&type->members[member_idx];
				}
				if(cstr_compare((char*)type->members[member_idx].name, list_desc->element_name))
				{
					return GameTypesFail(table, path, "a list's element name is the name of a member of its asset", list_desc->element_name);
				}
			}
			if(!member || (member->meta_type != MetaType_buffer_t) || (member->flags & MemberFlag_IsPointer))
			{
				return GameTypesFail(table, path, "a list of a class of asset is not a buffer_t member of its struct", list_desc->member);
			}
			if((list_desc->element_meta_type == MetaType_none) || (list_desc->element_meta_type >= theirs->reflection_count))
			{
				return GameTypesFail(table, path, "a list's elements are not in its reflection", list_desc->member);
			}
			u32 element_meta_type = engine_type_of[list_desc->element_meta_type];
			type_definition *element_type = GameTypesTableType(table, element_meta_type);
			if(!element_type || !(element_type->flags & TypeFlag_IsStruct) || (element_type->size == 0))
			{
				return GameTypesFail(table, path, "a list's elements are not a struct", list_desc->member);
			}
			game_asset_list_t *list = &asset_type->lists[asset_type->list_count++];
			list->member = (char*)member->name; // the copy's: it lives in this table
			list->element_name = GameTypesCopyText(table, list_desc->element_name);
			list->offset = member->offset;
			list->element_meta_type = element_meta_type;
			list->element_size = element_type->size;
			if(!list->element_name)
			{
				return GameTypesFail(table, path, "their names do not fit (GAME_TYPES_TEXT_SIZE)", list_desc->element_name);
			}
		}
	}
	for(u32 slot = 0;
		slot < GAME_ASSET_TYPES_MAX;
		++slot)
	{
		game_asset_type_t *asset_type = &table->asset_types[slot];
		if(asset_type->desc.type == AssetType_None)
		{
			continue;
		}
		table->asset_type_order[table->asset_type_count++] = slot;
		type_definition *type = GameTypesTableType(table, asset_type->desc.meta_type);
		fingerprint = GameTypesHash(fingerprint, &asset_type->desc.type, sizeof(asset_type->desc.type));
		fingerprint = GameTypesHashText(fingerprint, asset_type->desc.name);
		fingerprint = GameTypesHashText(fingerprint, asset_type->folder);
		fingerprint = GameTypesHashText(fingerprint, type->name);
		for(u32 list_idx = 0;
			list_idx < asset_type->list_count;
			++list_idx)
		{
			game_asset_list_t *list = &asset_type->lists[list_idx];
			fingerprint = GameTypesHashText(fingerprint, list->member);
			fingerprint = GameTypesHashText(fingerprint, list->element_name);
			fingerprint = GameTypesHash(fingerprint, &list->element_size, sizeof(list->element_size));
		}
	}

	table->fingerprint = fingerprint;
	g_game_types.b_pending = true;
	return true;
}

global_f b32
GameTypesHasPending()
{
	return g_game_types.b_pending;
}

global_f b32
GameTypesPendingIsSame()
{
	if(!g_game_types.b_pending)
	{
		return true;
	}
	return g_game_types.tables[1 - g_game_types.current]->fingerprint == GameTypesCurrent()->fingerprint;
}

global_f void
GameTypesApplyPending()
{
	if(!g_game_types.b_pending)
	{
		return;
	}
	g_game_types.current = 1 - g_game_types.current;
	g_game_types.b_pending = false;
	LOG(LogGameModule, Log, "The game's types are in use: %u components, %u classes of asset, %u types of its own",
	    GameTypesCurrent()->component_count, GameTypesCurrent()->asset_type_count, GameTypesCurrent()->type_count);
}

global_f void
GameTypesClear()
{
	for(u32 idx = 0;
		idx < ArrayCount(g_game_types.tables);
		++idx)
	{
		if(g_game_types.tables[idx])
		{
			GameTypesTableEmpty(g_game_types.tables[idx]);
		}
	}
	g_game_types.b_pending = false;
}

global_f type_definition*
GameTypesFindType(u32 meta_type)
{
	game_types_table_t *table = GameTypesCurrent();
	if(!table || (meta_type < MetaType_num))
	{
		return 0;
	}
	return GameTypesTableType(table, meta_type);
}

global_f u32
GameTypesFindTypeByName(char *name)
{
	game_types_table_t *table = GameTypesCurrent();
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
GameTypesFindComponent(u32 type)
{
	game_types_table_t *table = GameTypesCurrent();
	if(!table || (type < GAME_COMPONENT_TYPE_FIRST) || (type >= GAME_COMPONENT_TYPE_FIRST + GAME_COMPONENT_TYPES_MAX))
	{
		return 0;
	}
	component_type_desc_t *component = &table->components[type - GAME_COMPONENT_TYPE_FIRST];
	return (component->type != ComponentType_None) ? component : 0;
}

global_f component_type_desc_t*
GameTypesFindComponentByName(char *name, u32 length)
{
	game_types_table_t *table = GameTypesCurrent();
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
GameTypesComponentCount()
{
	game_types_table_t *table = GameTypesCurrent();
	return table ? table->component_count : 0;
}

global_f component_type_desc_t*
GameTypesComponentAt(u32 idx)
{
	game_types_table_t *table = GameTypesCurrent();
	if(!table || (idx >= table->component_count))
	{
		return 0;
	}
	return &table->components[table->component_order[idx]];
}

global_f char*
GameTypesGameModeName(u32 type)
{
	game_types_table_t *table = GameTypesCurrent();
	if(!table || (type >= GAME_MODE_TYPES_MAX))
	{
		return 0;
	}
	return table->game_mode_names[type];
}

global_f u32
GameTypesFindGameModeByName(char *name, u32 length)
{
	game_types_table_t *table = GameTypesCurrent();
	return table ? GameTypesFindGameModeIn(table, name, length) : 0;
}

global_f u32
GameTypesGameModeDefault()
{
	game_types_table_t *table = GameTypesCurrent();
	return table ? table->game_mode_default : 0;
}

global_f u32
GameTypesGameModeCount()
{
	game_types_table_t *table = GameTypesCurrent();
	return table ? table->game_mode_count : 0;
}

global_f u32
GameTypesGameModeAt(u32 idx)
{
	game_types_table_t *table = GameTypesCurrent();
	if(!table || (idx >= table->game_mode_count))
	{
		return 0;
	}
	return table->game_mode_order[idx];
}

global_f game_asset_type_t*
GameTypesFindAssetType(u32 type)
{
	game_types_table_t *table = GameTypesCurrent();
	if(!table || (type < GAME_ASSET_TYPE_FIRST) || (type >= GAME_ASSET_TYPE_FIRST + GAME_ASSET_TYPES_MAX))
	{
		return 0;
	}
	game_asset_type_t *asset_type = &table->asset_types[type - GAME_ASSET_TYPE_FIRST];
	return (asset_type->desc.type != AssetType_None) ? asset_type : 0;
}

global_f u32
GameTypesAssetTypeCount()
{
	game_types_table_t *table = GameTypesCurrent();
	return table ? table->asset_type_count : 0;
}

global_f game_asset_type_t*
GameTypesAssetTypeAt(u32 idx)
{
	game_types_table_t *table = GameTypesCurrent();
	if(!table || (idx >= table->asset_type_count))
	{
		return 0;
	}
	return &table->asset_types[table->asset_type_order[idx]];
}

global_f u64
GameTypesFingerprint()
{
	game_types_table_t *table = GameTypesCurrent();
	return table ? table->fingerprint : 0;
}
