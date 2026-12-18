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
