/* date = December 17th 2026 */

static const component_type_desc_t k_component_types[] =
{
	// Mesh has no on_changed: another .obj or texture means importing again and freeing the old GPU mesh, which the
	// renderer cannot do yet (decided: read only until then).
	{ ComponentType_None,   "None",   MetaType_none,               0,                          0,                   0,                             0,                              0,                            0                            },
	{ ComponentType_Mesh,   "Mesh",   MetaType_mesh_component_t,   sizeof(mesh_component_t),   MeshComponentInit,   mesh_component_t_OnAttached,   mesh_component_t_OnTransform,   0,                            mesh_component_t_OnDestroy   },
	{ ComponentType_Sprite, "Sprite", MetaType_sprite_component_t, sizeof(sprite_component_t), SpriteComponentInit, sprite_component_t_OnAttached, sprite_component_t_OnTransform, sprite_component_t_OnChanged, sprite_component_t_OnDestroy },
};
static_assert(ArrayCount(k_component_types) == ComponentType_Num, "One entry per component type, in enum order");
static_assert(sizeof(mesh_component_t) <= MAX_COMPONENT_SIZE, "mesh_component_t does not fit in a component slot");
static_assert(sizeof(sprite_component_t) <= MAX_COMPONENT_SIZE, "sprite_component_t does not fit in a component slot");

global_f component_type_desc_t*
ComponentFindType(u8 type)
{
	if(type >= ArrayCount(k_component_types))
	{
		return 0;
	}
	// k_ tables are the only const: the cast lives here.
	return (component_type_desc_t*)&k_component_types[type];
}

global_f void
ComponentCopySaved(component_type_desc_t *type, void *dest, void *src)
{
	if(type->init)
	{
		type->init(dest);
	}
	else
	{
		bytes_set(dest, 0, type->size);
	}
	SerializerCopyMembers(type->meta_type, dest, src);
}

/* Which properties are assets. A table and not a reflection flag: marking it in MY_PROPERTY would need the
 * reflection tool to read arguments. A test checks every entry names a string_t* member of its component. */
static const component_asset_property_desc_t k_component_asset_properties[] =
{
	{ ComponentType_Mesh,   "file_name",    AssetType_Mesh    },
	{ ComponentType_Mesh,   "texture_name", AssetType_Texture },
	{ ComponentType_Sprite, "texture_name", AssetType_Texture },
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
	return 0;
}
