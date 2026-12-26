/* date = December 20th 2026 */

/* One copy of what a DLL declared, in the engine's memory. */
struct game_module_data_table_t
{
	component_type_desc_t components[GAME_TYPES_MAX];           // in number order (GameModuleDataSortTypes): what the engine's table gets
	u32 component_count;
	asset_type_desc_t asset_types[GAME_TYPES_MAX];              // the same
	u32 asset_type_count;
	type_definition types[GAME_MODULE_DATA_REFLECTION_MAX];     // its own types: engine number MetaType_num + idx
	u32 type_count;
	game_mode_type_desc_t game_modes[GAME_MODE_TYPES_MAX];      // in the order the game listed them, their names copied
	u32 game_mode_count;
	u32 game_mode_default;
	blueprint_function_desc_t functions[BLUEPRINT_ADDED_FUNCTIONS_MAX]; // in the order the game listed them, without their code
	u32 function_count;
	arena_t text;                                               // names and member lists
	u64 fingerprint;
};

/* A game component is only data: nothing to show again when the editor changes it. Not 0: 0 would make it read only. */
internal_f void
GameComponentChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
}

internal_f game_module_data_table_t*
GameModuleDataInUse(game_module_data_registry_t *module_data)
{
	return module_data->tables[module_data->current];
}

internal_f void
GameModuleDataTableEmpty(game_module_data_table_t *table)
{
	table->component_count = 0;
	table->asset_type_count = 0;
	table->type_count = 0;
	table->game_mode_count = 0;
	table->game_mode_default = 0;
	table->function_count = 0;
	table->fingerprint = 0;
	reset_arena(&table->text);
}

global_f u64
GameModuleDataMemoryFor()
{
	return 2 * ((u64)sizeof(game_module_data_table_t) + GAME_MODULE_DATA_TEXT_SIZE);
}

global_f b32
GameModuleDataInit(game_module_data_registry_t *module_data, arena_t *memory)
{
	*module_data = {};
	u64 table_size = sizeof(game_module_data_table_t) + GAME_MODULE_DATA_TEXT_SIZE;
	if(!memory || (memory->used + 2 * table_size > memory->size))
	{
		LOG(LogGameModule, Error, "No memory for the game's types: %llu bytes needed", 2 * table_size);
		return false;
	}
	for(u32 idx = 0;
		idx < ArrayCount(module_data->tables);
		++idx)
	{
		game_module_data_table_t *table = push_struct_zeroed(memory, game_module_data_table_t);
		table->text.data = (u8*)push_size(memory, GAME_MODULE_DATA_TEXT_SIZE);
		table->text.size = GAME_MODULE_DATA_TEXT_SIZE;
		module_data->tables[idx] = table;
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

/* Logs what is wrong with this DLL's types and leaves the table empty. Always false. */
internal_f b32
GameModuleDataFail(game_module_data_table_t *table, char *path, char *what, char *name)
{
	LOG(LogGameModule, Error, "%s: its types are not valid, %s (%s)", path, what, name ? name : (char*)"");
	GameModuleDataTableEmpty(table);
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
			*fingerprint = GameModuleDataHash(*fingerprint, &member->array_count, sizeof(member->array_count)); // another size, another shape
		}
		copy->members = members;
	}

	// Each array of the new types holds something, and not pointers: its reflection may be written by hand.
	for(u32 idx = 0;
		idx < table->type_count;
		++idx)
	{
		type_definition *type = &table->types[idx];
		for(u32 member_idx = 0;
			member_idx < type->member_count;
			++member_idx)
		{
			member_definition *member = (member_definition*)&type->members[member_idx];
			if((member->flags & MemberFlag_IsArray) && ((member->array_count == 0) || (member->flags & MemberFlag_IsPointer)))
			{
				return GameModuleDataFail(table, path, "an array of no elements, or of pointers", member->name);
			}
		}
	}
	return true;
}

/* What every type it declares must be, whatever its kind: a name, a number of its own range not taken, a word in the files that is
 * not taken (by another of its types or one of the engine's), a struct of its reflection. */
internal_f b32
GameModuleDataCheckType(game_module_data_table_t *table, game_module_data_t *theirs, class_desc_t *desc, u32 meta_type, b32 *id_taken,
                        char *path)
{
	// A name and a kind the engine knows.
	if(!desc->name || !desc->name[0])
	{
		return GameModuleDataFail(table, path, "a type has no name", 0);
	}
	if((desc->kind <= ClassKind_None) || (desc->kind >= ClassKind_Num))
	{
		return GameModuleDataFail(table, path, "a type of no known kind", desc->name);
	}
	if(desc->kind == ClassKind_Asset)
	{
		return GameModuleDataFail(table, path, "an asset with code of its own can only be the engine's, a game's is a Data Asset", desc->name);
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
	for(u32 idx = 0;
		idx < table->component_count;
		++idx)
	{
		if(cstr_compare(table->components[idx].name, desc->name))
		{
			return GameModuleDataFail(table, path, "two types have the same name", desc->name);
		}
	}
	for(u32 idx = 0;
		idx < table->asset_type_count;
		++idx)
	{
		if(cstr_compare(table->asset_types[idx].file_name, desc->name))
		{
			return GameModuleDataFail(table, path, "two types have the same name", desc->name);
		}
	}

	// Its struct, a struct of its reflection.
	if((desc->meta_type == MetaType_none) || (desc->meta_type >= theirs->reflection_count))
	{
		return GameModuleDataFail(table, path, "a type's struct is not in its reflection", desc->name);
	}
	type_definition *type = GameModuleDataTableType(table, meta_type);
	if(!type || !(type->flags & TypeFlag_IsStruct))
	{
		return GameModuleDataFail(table, path, "a type's reflection is not a struct", desc->name);
	}
	return true;
}

/* A type whose data lives in an actor: a component, behaving like the engine's to the level files, the serializer and the editor. */
internal_f b32
GameModuleDataAddComponentType(game_module_data_table_t *table, class_desc_t *desc, u32 meta_type, type_definition *type, char *path)
{
	// A struct that fits in a component slot (its arrays inside it). No default values: a new one is all zero (ComponentTypeInit).
	if((type->size == 0) || (type->size > MAX_COMPONENT_SIZE))
	{
		return GameModuleDataFail(table, path, "a component does not fit in a component slot (MAX_COMPONENT_SIZE)", desc->name);
	}

	// Its row, its name copied: the DLL can go.
	component_type_desc_t *component = &table->components[table->component_count++];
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
	return true;
}

/* A type whose data lives in its own file, only data: a Data Asset, a class of asset like the engine's reflected ones (Texture, Mesh): a
 * row of asset_type_desc_t the registry, the reader and the editor use without knowing whose it is. */
internal_f b32
GameModuleDataAddAssetType(game_module_data_table_t *table, class_desc_t *desc, u32 meta_type, type_definition *type, char *path)
{
	// Its row: its word is its category too.
	asset_type_desc_t *asset_type_desc = &table->asset_types[table->asset_type_count++];
	*asset_type_desc = {};
	asset_type_desc->asset_type = desc->id;
	asset_type_desc->name = GameModuleDataCopyText(table, desc->name);
	asset_type_desc->file_name = asset_type_desc->name;
	asset_type_desc->meta_type = meta_type;
	asset_type_desc->kind = desc->kind;
	if(!asset_type_desc->name)
	{
		return GameModuleDataFail(table, path, "their names do not fit (GAME_MODULE_DATA_TEXT_SIZE)", desc->name);
	}

	// The texts it is made from: ".txt", a folder of data/, and a member that says which one.
	if(!desc->text_extension && !desc->text_folder)
	{
		return true;
	}
	if(!desc->text_extension || !desc->text_folder || (desc->text_extension[0] != '.') || !desc->text_folder[0])
	{
		return GameModuleDataFail(table, path, "a Data Asset made from a text needs the extension of the texts and their folder", desc->name);
	}
	b32 b_source = false;
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		b_source = b_source || AssetFileMemberIsSource((member_definition*)&type->members[idx]);
	}
	if(!b_source)
	{
		return GameModuleDataFail(table, path, "a Data Asset made from a text needs a member name_t source", desc->name);
	}
	asset_type_desc->text_extension = GameModuleDataCopyText(table, desc->text_extension);
	asset_type_desc->text_folder = GameModuleDataCopyText(table, desc->text_folder);
	if(!asset_type_desc->text_extension || !asset_type_desc->text_folder)
	{
		return GameModuleDataFail(table, path, "their names do not fit (GAME_MODULE_DATA_TEXT_SIZE)", desc->name);
	}
	return true;
}

typedef b32 game_type_add_t(game_module_data_table_t *table, class_desc_t *desc, u32 meta_type, type_definition *type, char *path);

/* Where each kind of type goes. */
struct game_type_kind_desc_t
{
	u32 kind;
	game_type_add_t *add;
};

static const game_type_kind_desc_t k_game_type_kinds[] =
{
	{ ClassKind_None,      0                              },
	{ ClassKind_Component, GameModuleDataAddComponentType },
	{ ClassKind_Asset,     0                              }, // only the engine's (GameModuleDataCheckType)
	{ ClassKind_DataAsset, GameModuleDataAddAssetType     },
};
static_assert((ArrayCount(k_game_type_kinds)) == ClassKind_Num, "One row per kind of game type, in enum order");

/* Its components and its data assets in number order, whatever order the DLL declared them in (what the engine's tables get); into the
 * fingerprint. At most GAME_TYPES_MAX of each: one insertion each. */
internal_f void
GameModuleDataSortTypes(game_module_data_table_t *table, u64 *fingerprint)
{
	for(u32 idx = 1;
		idx < table->component_count;
		++idx)
	{
		component_type_desc_t held = table->components[idx];
		u32 at = idx;
		for(;
			(at > 0) && (table->components[at - 1].type > held.type);
			--at)
		{
			table->components[at] = table->components[at - 1];
		}
		table->components[at] = held;
	}
	for(u32 idx = 1;
		idx < table->asset_type_count;
		++idx)
	{
		asset_type_desc_t held = table->asset_types[idx];
		u32 at = idx;
		for(;
			(at > 0) && (table->asset_types[at - 1].asset_type > held.asset_type);
			--at)
		{
			table->asset_types[at] = table->asset_types[at - 1];
		}
		table->asset_types[at] = held;
	}

	// A component: its number, name, struct and size.
	for(u32 idx = 0;
		idx < table->component_count;
		++idx)
	{
		component_type_desc_t *component = &table->components[idx];
		type_definition *type = GameModuleDataTableType(table, component->meta_type);
		*fingerprint = GameModuleDataHash(*fingerprint, &component->type, sizeof(component->type));
		*fingerprint = GameModuleDataHashText(*fingerprint, component->name);
		*fingerprint = GameModuleDataHashText(*fingerprint, type->name);
		*fingerprint = GameModuleDataHash(*fingerprint, &component->size, sizeof(component->size));
	}

	// A class of asset: its number, name and struct.
	for(u32 idx = 0;
		idx < table->asset_type_count;
		++idx)
	{
		asset_type_desc_t *asset_type_desc = &table->asset_types[idx];
		type_definition *type = GameModuleDataTableType(table, asset_type_desc->meta_type);
		*fingerprint = GameModuleDataHash(*fingerprint, &asset_type_desc->asset_type, sizeof(asset_type_desc->asset_type));
		*fingerprint = GameModuleDataHashText(*fingerprint, asset_type_desc->name);
		*fingerprint = GameModuleDataHashText(*fingerprint, type->name);
	}
}

/* A game mode of this table with that number, 0 if there is none. */
internal_f game_mode_type_desc_t*
GameModuleDataFindGameMode(game_module_data_table_t *table, u32 type)
{
	for(u32 idx = 0;
		idx < table->game_mode_count;
		++idx)
	{
		if(table->game_modes[idx].type == type)
		{
			return &table->game_modes[idx];
		}
	}
	return 0;
}

/* Its game modes: number and name each (what a level says). They do not count in the fingerprint: nothing in memory has their shape. */
internal_f b32
GameModuleDataReadGameModes(game_module_data_table_t *table, game_module_data_t *theirs, char *path)
{
	if(theirs->game_mode_count > GAME_MODE_TYPES_MAX)
	{
		return GameModuleDataFail(table, path, "more game modes than GAME_MODE_TYPES_MAX", 0);
	}
	for(u32 idx = 0;
		idx < theirs->game_mode_count;
		++idx)
	{
		// A name, a number of its range, neither taken.
		game_mode_type_desc_t *desc = &theirs->game_modes[idx];
		if(!desc->name || !desc->name[0])
		{
			return GameModuleDataFail(table, path, "a game mode has no name", 0);
		}
		if((desc->type == 0) || (desc->type >= GAME_MODE_TYPES_MAX))
		{
			return GameModuleDataFail(table, path, "a game mode is out of its numbers (1 .. GAME_MODE_TYPES_MAX - 1)", desc->name);
		}
		if(GameModuleDataFindGameMode(table, desc->type))
		{
			return GameModuleDataFail(table, path, "two game modes have the same number", desc->name);
		}
		for(u32 other = 0;
			other < table->game_mode_count;
			++other)
		{
			if(cstr_compare(table->game_modes[other].name, desc->name))
			{
				return GameModuleDataFail(table, path, "two game modes have the same name", desc->name);
			}
		}

		// Its row, its name copied.
		game_mode_type_desc_t *game_mode = &table->game_modes[table->game_mode_count];
		game_mode->type = desc->type;
		game_mode->name = GameModuleDataCopyText(table, desc->name);
		if(!game_mode->name)
		{
			return GameModuleDataFail(table, path, "their names do not fit (GAME_MODULE_DATA_TEXT_SIZE)", desc->name);
		}
		++table->game_mode_count;
	}
	if((theirs->game_mode_count > 0) && !GameModuleDataFindGameMode(table, theirs->game_mode_default))
	{
		return GameModuleDataFail(table, path, "its default game mode is not one of its game modes", 0);
	}
	table->game_mode_default = theirs->game_mode_default;
	return true;
}

/* What its blueprints can call and hear: a name nobody has, a component of its own, a struct of its reflection for its parameters. Their
 * code stays in the DLL, which registers it while it runs (BlueprintManagerRegister). They do not count in the fingerprint: a blueprint
 * keeps their names. */
internal_f b32
GameModuleDataReadFunctions(game_module_data_table_t *table, game_module_data_t *theirs, u32 *engine_type_of, char *path)
{
	if(theirs->function_count > BLUEPRINT_ADDED_FUNCTIONS_MAX)
	{
		return GameModuleDataFail(table, path, "more blueprint functions than BLUEPRINT_ADDED_FUNCTIONS_MAX", 0);
	}
	for(u32 idx = 0;
		idx < theirs->function_count;
		++idx)
	{
		// A name and a kind the engine knows.
		blueprint_function_desc_t *desc = &theirs->functions[idx];
		if(!desc->name || !desc->name[0])
		{
			return GameModuleDataFail(table, path, "a blueprint function has no name", 0);
		}
		if((desc->kind <= BlueprintFunction_None) || (desc->kind > BlueprintFunction_Value))
		{
			return GameModuleDataFail(table, path, "a blueprint function of no known kind", desc->name);
		}

		// Its name: not one of the engine's, nor another of its own.
		for(u32 engine_idx = 0;
			engine_idx < BlueprintFunctionEngineCount();
			++engine_idx)
		{
			if(cstr_compare(BlueprintFunctionAt(engine_idx)->name, desc->name))
			{
				return GameModuleDataFail(table, path, "a blueprint function has the name of one of the engine's", desc->name);
			}
		}
		for(u32 other = 0;
			other < table->function_count;
			++other)
		{
			if(cstr_compare(table->functions[other].name, desc->name))
			{
				return GameModuleDataFail(table, path, "two blueprint functions have the same name", desc->name);
			}
		}

		// Its component, one of those it declares (0 = of none).
		b32 b_component = (desc->component == 0);
		for(u32 component = 0;
			component < table->component_count;
			++component)
		{
			b_component = b_component || (table->components[component].type == desc->component);
		}
		if(!b_component)
		{
			return GameModuleDataFail(table, path, "a blueprint function is of a component that is not there", desc->name);
		}

		// The Data Asset whose event it is, the same.
		b32 b_asset_type = (desc->asset_type == 0);
		for(u32 asset = 0;
			asset < table->asset_type_count;
			++asset)
		{
			b_asset_type = b_asset_type || (table->asset_types[asset].asset_type == desc->asset_type);
		}
		if(!b_asset_type)
		{
			return GameModuleDataFail(table, path, "a blueprint function is of a Data Asset that is not there", desc->name);
		}

		// The classes of its assets: the engine's or one of those it declares (0 = any).
		b32 b_classes = (desc->loaded_count <= ArrayCount(desc->asset_types));
		for(u32 parameter = 0;
			parameter < ArrayCount(desc->asset_types);
			++parameter)
		{
			b32 b_class = (desc->asset_types[parameter] == 0) ? (parameter >= desc->loaded_count) : false;
			for(u32 asset = 0;
				asset < table->asset_type_count;
				++asset)
			{
				b_class = b_class || ((desc->asset_types[parameter] != 0) && (table->asset_types[asset].asset_type == desc->asset_types[parameter]));
			}
			b_classes = b_classes && b_class;
		}
		if(!b_classes)
		{
			return GameModuleDataFail(table, path, "an asset of a blueprint function is of a Data Asset that is not there", desc->name);
		}

		// The mode whose state it asks for, one of those it declares (0 = none).
		if((desc->game_mode != 0) && !GameModuleDataFindGameMode(table, desc->game_mode))
		{
			return GameModuleDataFail(table, path, "a blueprint function is of a game mode that is not there", desc->name);
		}

		// The struct of its parameters, by the engine's number.
		if((desc->parameters >= theirs->reflection_count) || ((desc->parameters != 0) && !(theirs->reflection[desc->parameters]->flags & TypeFlag_IsStruct)))
		{
			return GameModuleDataFail(table, path, "the parameters of a blueprint function are not a struct of its reflection", desc->name);
		}

		// What it gives, if it is a value and only then: a type of its reflection.
		b32 b_value = (desc->kind == BlueprintFunction_Value) || ((desc->kind == BlueprintFunction_Action) && (desc->result != 0));
		if((desc->result >= theirs->reflection_count) || ((desc->result != 0) != (b_value != 0)))
		{
			return GameModuleDataFail(table, path, "what a blueprint function gives is not a type of its reflection", desc->name);
		}

		// Its row, its texts copied.
		blueprint_function_desc_t *function = &table->functions[table->function_count];
		*function = {};
		function->kind = desc->kind;
		function->name = GameModuleDataCopyText(table, desc->name);
		function->help = GameModuleDataCopyText(table, desc->help ? desc->help : (char*)"");
		function->title = desc->title ? GameModuleDataCopyText(table, desc->title) : 0;
		function->category = desc->category ? GameModuleDataCopyText(table, desc->category) : 0;
		function->component = desc->component;
		b32 b_of_mode = (desc->kind == BlueprintFunction_Event) && (desc->game_mode != 0); // who hears it is a GameMode asset, a class of the engine
		function->asset_type = b_of_mode ? (u32)AssetType_GameMode : desc->asset_type;
		function->b_actor = desc->b_actor;
		function->game_mode = desc->game_mode;
		function->parameters = (desc->parameters != 0) ? engine_type_of[desc->parameters] : (u32)MetaType_none;
		function->result = b_value ? engine_type_of[desc->result] : (u32)MetaType_none;
		bytes_copy(function->asset_types, desc->asset_types, sizeof(function->asset_types));
		function->loaded_count = desc->loaded_count;
		if(!function->name || !function->help || (desc->title && !function->title) || (desc->category && !function->category))
		{
			return GameModuleDataFail(table, path, "their names do not fit (GAME_MODULE_DATA_TEXT_SIZE)", desc->name);
		}
		++table->function_count;
	}
	return true;
}

global_f b32
GameModuleDataRead(game_module_data_registry_t *module_data, game_module_data_t *theirs, char *path)
{
	game_module_data_table_t *table = module_data->tables[1 - module_data->current];
	if(!table)
	{
		LOG(LogGameModule, Error, "%s: the game's types have no memory (GameModuleDataInit)", path);
		return false;
	}
	GameModuleDataTableEmpty(table);
	module_data->b_pending = false;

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
		class_desc_t *desc = &theirs->types[idx];
		u32 meta_type = (desc->meta_type < GAME_MODULE_DATA_REFLECTION_MAX) ? engine_type_of[desc->meta_type] : MetaType_none;
		if(!GameModuleDataCheckType(table, theirs, desc, meta_type, id_taken, path))
		{
			return false;
		}
		if(!k_game_type_kinds[desc->kind].add(table, desc, meta_type, GameModuleDataTableType(table, meta_type), path))
		{
			return false;
		}
		id_taken[desc->id - GAME_TYPE_FIRST] = true;
	}
	GameModuleDataSortTypes(table, &fingerprint);

	// Its game modes.
	if(!GameModuleDataReadGameModes(table, theirs, path))
	{
		return false;
	}

	// What its blueprints can call.
	if(!GameModuleDataReadFunctions(table, theirs, engine_type_of, path))
	{
		return false;
	}

	table->fingerprint = fingerprint;
	module_data->b_pending = true;
	return true;
}

global_f b32
GameModuleDataHasPending(game_module_data_registry_t *module_data)
{
	return module_data->b_pending;
}

global_f b32
GameModuleDataPendingIsSame(game_module_data_registry_t *module_data)
{
	if(!module_data->b_pending)
	{
		return true;
	}
	return module_data->tables[1 - module_data->current]->fingerprint == GameModuleDataInUse(module_data)->fingerprint;
}

global_f void
GameModuleAddGameData(game_module_data_registry_t *module_data, engine_shared_data_t *shared_data)
{
	game_module_data_table_t *in_use = GameModuleDataInUse(module_data);
	game_mode_manager_t *game_mode_manager = SUBSYSTEM(shared_data, GameModeManager);

	// What was added before goes: the code may be other and declare other things.
	ReflectionRemoveAddedTypes();
	ComponentTypesRemoveAdded();
	AssetTypesRemoveAdded();
	GameModeManagerRemoveAddedModes(game_mode_manager);
	BlueprintFunctionsRemoveAdded();

	// What it declares, to the table of each thing: from now on, as the engine's own.
	ReflectionAddTypes(in_use->types, in_use->type_count);
	ComponentTypesAdd(in_use->components, in_use->component_count);
	AssetTypesAdd(in_use->asset_types, in_use->asset_type_count);
	GameModeManagerAddModes(game_mode_manager, in_use->game_modes, in_use->game_mode_count, in_use->game_mode_default);
	BlueprintFunctionsAdd(in_use->functions, in_use->function_count);
}

global_f void
GameModuleDataApplyPending(game_module_data_registry_t *module_data, engine_shared_data_t *shared_data)
{
	if(!module_data->b_pending)
	{
		return;
	}
	module_data->current = 1 - module_data->current;
	module_data->b_pending = false;
	GameModuleAddGameData(module_data, shared_data);
	game_module_data_table_t *in_use = GameModuleDataInUse(module_data);
	LOG(LogGameModule, Log, "The game's types are in use: %u components, %u data assets, %u types of its own, %u blueprint functions", in_use->component_count,
	    in_use->asset_type_count, in_use->type_count, in_use->function_count);
}

global_f void
GameModuleDataClear(game_module_data_registry_t *module_data, engine_shared_data_t *shared_data)
{
	// Both copies empty, and nothing of them in the engine's tables.
	for(u32 idx = 0;
		idx < ArrayCount(module_data->tables);
		++idx)
	{
		if(module_data->tables[idx])
		{
			GameModuleDataTableEmpty(module_data->tables[idx]);
		}
	}
	module_data->b_pending = false;
	if(module_data->tables[module_data->current])
	{
		GameModuleAddGameData(module_data, shared_data);
	}
}

global_f u64
GameModuleDataFingerprint(game_module_data_registry_t *module_data)
{
	game_module_data_table_t *in_use = module_data->tables[module_data->current];
	return in_use ? in_use->fingerprint : 0;
}
