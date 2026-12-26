/* date = December 26th 2026 */

/* object_manager.h. */

global_f b32
ObjectManagerInit(object_manager_t *object_manager, arena_t *memory, engine_shared_data_t *shared_data)
{
	bytes_set(object_manager, 0, sizeof(*object_manager));
	object_manager->shared_data = shared_data;
	return true;
}

global_f void*
ObjectManagerCreate(object_manager_t *object_manager, soft_asset_t soft, u32 asset_type)
{
	// What it is a copy of: it says why if it cannot be read.
	void *asset = object_manager ? AssetManagerGet(SUBSYSTEM(object_manager->shared_data, AssetManager), soft, asset_type) : 0;
	if(!asset)
	{
		return 0;
	}
	type_definition *type = ReflectionFindType(AssetTypeDesc(asset_type)->meta_type);
	if(!type || (type->size > OBJECT_SIZE_MAX))
	{
		LOG(LogAssetManager, Error, "%s cannot be an object: its struct is over %u bytes (OBJECT_SIZE_MAX)", NameText(soft.path), (u32)OBJECT_SIZE_MAX);
		return 0;
	}

	// A free place.
	for(u32 idx = 0;
		idx < ArrayCount(object_manager->objects);
		++idx)
	{
		object_t *object = &object_manager->objects[idx];
		if(object->handle.value != 0)
		{
			continue;
		}
		*object = {};
		object->handle.value = ++object_manager->created;
		object->asset = soft;
		object->asset_type = asset_type;
		bytes_copy(object->data, asset, type->size);
		return object->data;
	}
	LOG(LogAssetManager, Error, "No room for an object of %s: there are %u already (OBJECTS_MAX)", NameText(soft.path), OBJECTS_MAX);
	return 0;
}

global_f object_handle_t
ObjectManagerHandleOf(object_manager_t *object_manager, void *data)
{
	for(u32 idx = 0;
		object_manager && (idx < ArrayCount(object_manager->objects));
		++idx)
	{
		if((void*)object_manager->objects[idx].data == data)
		{
			return object_manager->objects[idx].handle;
		}
	}
	return {};
}

global_f object_t*
ObjectManagerFind(object_manager_t *object_manager, object_handle_t handle)
{
	for(u32 idx = 0;
		object_manager && (handle.value != 0) && (idx < ArrayCount(object_manager->objects));
		++idx)
	{
		if(object_manager->objects[idx].handle.value == handle.value)
		{
			return &object_manager->objects[idx];
		}
	}
	return 0;
}

global_f void
ObjectManagerMarkUsed(object_manager_t *object_manager, object_handle_t handle)
{
	object_t *object = ObjectManagerFind(object_manager, handle);
	if(object)
	{
		object->b_used = true;
	}
}

global_f void
ObjectManagerRemoveUnused(object_manager_t *object_manager)
{
	for(u32 idx = 0;
		object_manager && (idx < ArrayCount(object_manager->objects));
		++idx)
	{
		object_t *object = &object_manager->objects[idx];
		if(!object->b_used)
		{
			object->handle = {};
		}
		object->b_used = false;
	}
}

global_f void
ObjectManagerClear(object_manager_t *object_manager)
{
	for(u32 idx = 0;
		object_manager && (idx < ArrayCount(object_manager->objects));
		++idx)
	{
		object_manager->objects[idx].handle = {};
	}
}

global_f b32
AssetTypeHasInputs(u32 asset_type)
{
	asset_type_desc_t *desc = AssetTypeIsDataAsset(asset_type) ? AssetTypeDesc(asset_type) : 0;
	type_definition *type = desc ? ReflectionFindType(desc->meta_type) : 0;
	for(u32 idx = 0;
		type && (idx < type->member_count);
		++idx)
	{
		if((type->members[idx].flags & MemberFlag_IsInput) || (type->members[idx].meta_type == MetaType_object_input_t))
		{
			return true;
		}
	}
	return false;
}

global_f name_t
AssetInputText(u32 asset_type, void *data, name_t name)
{
	asset_type_desc_t *desc = AssetTypeDesc(asset_type);
	type_definition *type = desc ? ReflectionFindType(desc->meta_type) : 0;
	for(u32 idx = 0;
		type && (idx < type->member_count);
		++idx)
	{
		member_definition *member = (member_definition*)&type->members[idx]; // the generated tables are const
		if((member->meta_type != MetaType_object_input_t) || !(member->flags & MemberFlag_IsArray))
		{
			continue;
		}
		object_input_t *inputs = (object_input_t*)((u8*)data + member->offset);
		for(u32 input = 0;
			input < member->array_count;
			++input)
		{
			if(!NameIsNone(inputs[input].name) && NameEquals(inputs[input].name, name))
			{
				return inputs[input].text;
			}
		}
	}
	return NAME_NONE;
}
