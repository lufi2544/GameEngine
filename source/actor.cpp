
global_f void
ActorSetTransform(actor_t *actor, transform_t *transform)
{
	actor->transform = *transform;
	
	for(u32 idx = 0;
		idx < actor->components_num;
		++idx)
	{
		component_memory_t *component = &actor->components[idx];
		component_type_desc_t *desc = ComponentFindType(component->type);
		if(desc && desc->on_transform)
		{
			desc->on_transform(actor, component->component);
		}
	}
}

callback_f void
ActorOnProxySet(void* mesh)
{
	
}

internal_f void
ActorAttachComponent(actor_t *actor, void* to_add_component, u32 size, u8 type, component_attached_callback_t callback)
{
	if(size > MAX_COMPONENT_SIZE)
	{
		printf("Component bigger than expected: Size %i, Expected %i \n", size, MAX_COMPONENT_SIZE);
		assert(false);
	}
	
	if(actor->components_num + 1 >= actor->components_max)
	{
		printf("Actor with id %i trying to attach component %i --> not enough space for more components.\n", actor->id, type);
		assert(false);
	}
	
	
	component_memory_t *component_memory = actor->components + actor->components_num++;
	
	void* component = push_size(&actor->components_memory, size);
	bytes_copy(component, to_add_component, size);
	
	component_memory->component = component;
	component_memory->type = type;	
	
	callback(actor, component_memory->component);
}

