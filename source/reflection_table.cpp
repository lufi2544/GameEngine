/* date = December 22nd 2026 */

/* The added types: whoever added them owns them (a module, in its memory). */
struct reflection_added_t
{
	type_definition *types;
	u32 count;
};

global reflection_added_t g_reflection_added;

global_f type_definition*
ReflectionFindType(u32 meta_type)
{
	// The engine's own: the generated table, const (the cast lives here).
	if(meta_type < MetaType_num)
	{
		return (type_definition*)get_type_definition(all_type_definitions, ArrayCount(all_type_definitions), meta_type);
	}

	// An added one, after them.
	u32 idx = meta_type - MetaType_num;
	return (idx < g_reflection_added.count) ? &g_reflection_added.types[idx] : 0;
}

global_f u32
ReflectionFindTypeByName(char *name)
{
	if(!name)
	{
		return MetaType_none;
	}
	for(u32 meta_type = 1;
		meta_type < MetaType_num + g_reflection_added.count;
		++meta_type)
	{
		type_definition *type = ReflectionFindType(meta_type);
		if(type && type->name && cstr_compare((char*)type->name, name))
		{
			return meta_type;
		}
	}
	return MetaType_none;
}

global_f void
ReflectionAddTypes(type_definition *types, u32 count)
{
	MAYORANA_ASSERT(types || (count == 0));
	g_reflection_added.types = types;
	g_reflection_added.count = count;
}

global_f void
ReflectionRemoveAddedTypes()
{
	g_reflection_added = {};
}
