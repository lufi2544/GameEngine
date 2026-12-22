/* date = December 17th 2026 */

/* What reflection does not know about each of the engine's components: what it does when it is made, attached, moved, edited and
 * destroyed. Its number, word, struct and size are generated (k_component_types_reflected, MY_STRUCT(Component=...)). */
struct component_type_callbacks_t
{
	u8 type;
	component_init_t init;
	component_attached_callback_t on_attached;
	component_transform_callback_t on_transform;
	component_changed_callback_t on_changed;
	component_destroy_callback_t on_destroy;
};

static const component_type_callbacks_t k_component_type_callbacks[] =
{
	{ ComponentType_None,         0,                         0,                                   0,                              0,                                  0                                  },
	{ ComponentType_Addon,        AddonComponentInit,        addon_component_t_OnAttached,        addon_component_t_OnTransform,  addon_component_t_OnChanged,        addon_component_t_OnDestroy        },
	{ ComponentType_Animation,    AnimationComponentInit,    animation_component_t_OnAttached,    0,                              animation_component_t_OnChanged,    animation_component_t_OnDestroy    }, // its Sprite is what is drawn
	{ ComponentType_Controllable, ControllableComponentInit, controllable_component_t_OnAttached, 0,                              controllable_component_t_OnChanged, controllable_component_t_OnDestroy }, // the player may possess it
	{ ComponentType_Light,        LightComponentInit,        light_component_t_OnAttached,        light_component_t_OnTransform,  light_component_t_OnChanged,        light_component_t_OnDestroy        },
	{ ComponentType_Mesh,         MeshComponentInit,         mesh_component_t_OnAttached,         mesh_component_t_OnTransform,   mesh_component_t_OnChanged,         mesh_component_t_OnDestroy         },
	{ ComponentType_PlayerStart,  PlayerStartComponentInit,  player_start_component_t_OnAttached, 0,                              player_start_component_t_OnChanged, 0                                  }, // where the player is born
	{ ComponentType_Sprite,       SpriteComponentInit,       sprite_component_t_OnAttached,       sprite_component_t_OnTransform, sprite_component_t_OnChanged,       sprite_component_t_OnDestroy       },
};
static_assert((ArrayCount(k_component_type_callbacks)) == ComponentType_Num, "One row of callbacks per component type");

/* The engine's components, whole: what is generated and their callbacks, put together once (ComponentTypesInit). By number. */
global component_type_desc_t g_component_types[ComponentType_Num];

global_f void
ComponentTypesInit()
{
	for(u32 idx = 0;
		idx < ComponentType_Num;
		++idx)
	{
		// Its generated row, and its callbacks by its number (the table's order is not the enum's).
		component_type_desc_t *component_type = &g_component_types[idx];
		*component_type = k_component_types_reflected[idx];
		for(u32 callbacks_idx = 0;
			callbacks_idx < ArrayCount(k_component_type_callbacks);
			++callbacks_idx)
		{
			component_type_callbacks_t *callbacks = (component_type_callbacks_t*)&k_component_type_callbacks[callbacks_idx];
			if(callbacks->type == component_type->type)
			{
				component_type->init = callbacks->init;
				component_type->on_attached = callbacks->on_attached;
				component_type->on_transform = callbacks->on_transform;
				component_type->on_changed = callbacks->on_changed;
				component_type->on_destroy = callbacks->on_destroy;
			}
		}
	}
}

/* The added component types (a module's, in its memory): rows in number order, from GAME_TYPE_FIRST. */
struct component_types_added_t
{
	component_type_desc_t *rows;
	u32 count;
};

global component_types_added_t g_component_types_added;

global_f component_type_desc_t*
ComponentFindType(u8 type)
{
	// The engine's own, by number (ComponentTypesInit put them together).
	MAYORANA_ASSERT(g_component_types[ComponentType_Num - 1].name); // ComponentTypesInit was called
	if(type < ComponentType_Num)
	{
		return &g_component_types[type];
	}

	// An added one.
	for(u32 idx = 0;
		idx < g_component_types_added.count;
		++idx)
	{
		if(g_component_types_added.rows[idx].type == type)
		{
			return &g_component_types_added.rows[idx];
		}
	}
	return 0;
}

global_f void
ComponentTypesAdd(component_type_desc_t *rows, u32 count)
{
	// Their numbers, never the engine's: whoever adds them checked them (a mistake here is the engine's).
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		MAYORANA_ASSERT((rows[idx].type >= GAME_TYPE_FIRST) && (rows[idx].type < GAME_TYPE_FIRST + GAME_TYPES_MAX));
	}
	g_component_types_added.rows = rows;
	g_component_types_added.count = count;
}

global_f void
ComponentTypesRemoveAdded()
{
	g_component_types_added = {};
}

global_f void
ComponentTypeInit(component_type_desc_t *type, void *dest)
{
	// Its init (the engine's: runtime fields too), or all zero (an added one: only data).
	if(type->init)
	{
		type->init(dest);
	}
	else
	{
		bytes_set(dest, 0, type->size);
	}
}

global_f u32
ComponentTypeCount()
{
	// From 1: ComponentType_None is not a component.
	return (ComponentType_Num - 1) + g_component_types_added.count;
}

global_f component_type_desc_t*
ComponentTypeAt(u32 idx)
{
	u32 engine_count = ComponentType_Num - 1;
	if(idx < engine_count)
	{
		return &g_component_types[idx + 1];
	}
	u32 added = idx - engine_count;
	return (added < g_component_types_added.count) ? &g_component_types_added.rows[added] : 0;
}

global_f void
ComponentCopySaved(component_type_desc_t *type, void *dest, void *src)
{
	ComponentTypeInit(type, dest);
	SerializerCopyMembers(type->meta_type, dest, src);
}

/* Which properties are assets. A table and not a reflection flag: marking it in MY_PROPERTY would need the
 * reflection tool to read arguments. A test checks every entry names a name_t member of its component. */
static const component_asset_property_desc_t k_component_asset_properties[] =
{
	{ ComponentType_Mesh,   "file_name",    AssetType_Mesh    },
	{ ComponentType_Mesh,   "texture_name", AssetType_Texture },
	{ ComponentType_Sprite, "texture_name", AssetType_Texture },
	{ ComponentType_Addon,  "shape",        AssetType_AddonShape },
	{ ComponentType_Animation, "animation", AssetType_Animation },
	{ ComponentType_PlayerStart, "actor_type", AssetType_Actor },
};

global_f u32
ComponentAssetPropertyCount()
{
	return ArrayCount(k_component_asset_properties);
}

global_f component_asset_property_desc_t*
ComponentAssetProperty(u32 idx)
{
	if(idx >= (ArrayCount(k_component_asset_properties)))
	{
		return 0;
	}
	// The table is const: the one cast for it.
	return (component_asset_property_desc_t*)&k_component_asset_properties[idx];
}

global_f name_t
ComponentAssetPath(component_memory_t *component, component_asset_property_desc_t *property)
{
	component_type_desc_t *desc = (component->type == property->component_type) ? ComponentFindType(component->type) : 0;
	type_definition *type = desc ? ReflectionFindType(desc->meta_type) : 0;
	if(!type)
	{
		return NAME_NONE;
	}
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		member_definition *member = SerializerMember(type, idx);
		if(cstr_compare(member->name, property->member_name))
		{
			return *(name_t*)((u8*)component->component + member->offset);
		}
	}
	return NAME_NONE;
}

global_f u32
ComponentAssetPropertyType(u32 component_type, char *member_name)
{
	for(u32 idx = 0;
		idx < ArrayCount(k_component_asset_properties);
		++idx)
	{
		component_asset_property_desc_t *desc = ComponentAssetProperty(idx);
		if((desc->component_type == component_type) && cstr_compare(desc->member_name, member_name))
		{
			return desc->asset_type;
		}
	}
	return AssetType_None;
}

global_f component_type_desc_t*
ComponentFindTypeByName(char *name, u32 length)
{
	// From 1: ComponentType_None is not a component you can put in a file.
	for(u32 idx = 1;
		idx < ComponentType_Num;
		++idx)
	{
		char *candidate = g_component_types[idx].name;
		u32 at = 0;
		while((at < length) && candidate[at] && (candidate[at] == name[at]))
		{
			++at;
		}

		if((at == length) && (candidate[at] == 0))
		{
			return &g_component_types[idx];
		}
	}
	for(u32 idx = 0;
		idx < g_component_types_added.count;
		++idx)
	{
		char *candidate = g_component_types_added.rows[idx].name;
		if((cstr_size(candidate) == length) && bytes_compare(candidate, name, length))
		{
			return &g_component_types_added.rows[idx];
		}
	}
	return 0;
}
