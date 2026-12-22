/* date = December 17th 2026 */

static const component_type_desc_t k_component_types[] =
{
	{ ComponentType_None,   "None",   MetaType_none,               0,                          0,                   0,                             0,                              0,                            0                            },
	{ ComponentType_Mesh,   "Mesh",   MetaType_mesh_component_t,   sizeof(mesh_component_t),   MeshComponentInit,   mesh_component_t_OnAttached,   mesh_component_t_OnTransform,   mesh_component_t_OnChanged,   mesh_component_t_OnDestroy   },
	{ ComponentType_Sprite, "Sprite", MetaType_sprite_component_t, sizeof(sprite_component_t), SpriteComponentInit, sprite_component_t_OnAttached, sprite_component_t_OnTransform, sprite_component_t_OnChanged, sprite_component_t_OnDestroy },
	{ ComponentType_Light,  "Light",  MetaType_light_component_t,  sizeof(light_component_t),  LightComponentInit,  light_component_t_OnAttached,  light_component_t_OnTransform,  light_component_t_OnChanged,  light_component_t_OnDestroy  },
	{ ComponentType_Addon,  "Addon",  MetaType_addon_component_t,  sizeof(addon_component_t),  AddonComponentInit,  addon_component_t_OnAttached,  addon_component_t_OnTransform,  addon_component_t_OnChanged,  addon_component_t_OnDestroy  },
	{ ComponentType_Animation, "Animation", MetaType_animation_component_t, sizeof(animation_component_t), AnimationComponentInit, animation_component_t_OnAttached, 0, animation_component_t_OnChanged, animation_component_t_OnDestroy }, // its Sprite is what is drawn
	{ ComponentType_Controllable, "Controllable", MetaType_controllable_component_t, sizeof(controllable_component_t), ControllableComponentInit, controllable_component_t_OnAttached, 0, controllable_component_t_OnChanged, controllable_component_t_OnDestroy }, // the player may possess it
	{ ComponentType_PlayerStart, "PlayerStart", MetaType_player_start_component_t, sizeof(player_start_component_t), PlayerStartComponentInit, player_start_component_t_OnAttached, 0, player_start_component_t_OnChanged, 0 }, // where the player is born
};
static_assert(sizeof(animation_component_t) <= MAX_COMPONENT_SIZE, "animation_component_t does not fit in a component slot");
static_assert(sizeof(addon_component_t) <= MAX_COMPONENT_SIZE, "addon_component_t does not fit in a component slot");
static_assert(ArrayCount(k_component_types) == ComponentType_Num, "One entry per component type, in enum order");
static_assert(sizeof(mesh_component_t) <= MAX_COMPONENT_SIZE, "mesh_component_t does not fit in a component slot");
static_assert(sizeof(sprite_component_t) <= MAX_COMPONENT_SIZE, "sprite_component_t does not fit in a component slot");
static_assert(sizeof(light_component_t) <= MAX_COMPONENT_SIZE, "light_component_t does not fit in a component slot");

global_f component_type_desc_t*
ComponentFindType(u8 type)
{
	if(type >= ArrayCount(k_component_types))
	{
		return GameModuleDataFindComponent(type);
	}
	// k_ tables are the only const: the cast lives here.
	return (component_type_desc_t*)&k_component_types[type];
}

global_f void
ComponentTypeInit(component_type_desc_t *type, void *dest)
{
	if(type->init)
	{
		type->init(dest);
	}
	else if(type->defaults)
	{
		bytes_copy(dest, type->defaults, type->size);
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
	return ((ArrayCount(k_component_types)) - 1) + GameModuleDataComponentCount();
}

global_f component_type_desc_t*
ComponentTypeAt(u32 idx)
{
	u32 engine_count = (ArrayCount(k_component_types)) - 1;
	if(idx < engine_count)
	{
		return (component_type_desc_t*)&k_component_types[idx + 1];
	}
	return GameModuleDataComponentAt(idx - engine_count);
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
	type_definition *type = desc ? SerializerFindType(desc->meta_type) : 0;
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
		idx < ArrayCount(k_component_types);
		++idx)
	{
		char *candidate = k_component_types[idx].name;
		u32 at = 0;
		while((at < length) && candidate[at] && (candidate[at] == name[at]))
		{
			++at;
		}

		if((at == length) && (candidate[at] == 0))
		{
			return (component_type_desc_t*)&k_component_types[idx];
		}
	}
	return GameModuleDataFindComponentByName(name, length);
}
