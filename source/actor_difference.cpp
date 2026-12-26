/* date = December 26th 2026 */

global_f level_actor_desc_t*
ActorTypesFind(actor_types_t *actor_types, name_t path)
{
	for(actor_type_t *it = actor_types->first;
		it;
		it = it->next)
	{
		if(NameEquals(it->path, path))
		{
			return it->desc;
		}
	}

	// push_size asserts when the arena is full: checked first.
	u64 needed = sizeof(actor_type_t) + sizeof(level_actor_desc_t) + 64; // and what aligning may take
	if(actor_types->arena->used + needed > actor_types->arena->size)
	{
		LOG(LogLevel, Error, "No memory to read the actor type %s", NameText(path));
		return 0;
	}
	actor_type_t *actor_type = push_struct_zeroed(actor_types->arena, actor_type_t);
	level_actor_desc_t *desc = push_struct_zeroed(actor_types->arena, level_actor_desc_t);
	actor_type->path = path;
	actor_type->next = actor_types->first;
	actor_types->first = actor_type;

	char error[SERIALIZER_ERROR_MAX];
	if(ActorAssetLoad(actor_types->shared_data, NameText(path), desc, error))
	{
		actor_type->desc = desc;
	}
	else
	{
		LOG(LogLevel, Error, "The actor type %s could not be read: %s", NameText(path), error);
	}
	return actor_type->desc;
}

global_f level_component_desc_t*
ActorDescFindComponent(level_actor_desc_t *actor, u8 component_type, u32 number)
{
	for(u32 idx = 0;
		idx < actor->component_count;
		++idx)
	{
		if(actor->components[idx].type != component_type)
		{
			continue;
		}
		if(number == 0)
		{
			return &actor->components[idx];
		}
		--number;
	}
	return 0;
}

global_f u32
ActorDescComponentNumber(level_actor_desc_t *actor, u32 idx)
{
	u32 number = 0;
	for(u32 before = 0;
		before < idx;
		++before)
	{
		number += (actor->components[before].type == actor->components[idx].type) ? 1 : 0;
	}
	return number;
}

/** The component idx is not as in the type: the type does not have it, or one of its members is another. */
internal_f b32
ActorDescComponentDiffers(level_actor_desc_t *actor, u32 idx, level_actor_desc_t *actor_type)
{
	level_component_desc_t *component = &actor->components[idx];
	level_component_desc_t *original = ActorDescFindComponent(actor_type, component->type, ActorDescComponentNumber(actor, idx));
	return !original || !SerializerMembersEqual(ComponentFindType(component->type)->meta_type, component->data, original->data);
}

/** The member is a struct written as a block: compared inside. Not an array, nor what goes in one line (a vec3, a name). */
internal_f b32
ActorDescMemberIsBlock(member_definition *member)
{
	type_definition *type = (member->flags & (MemberFlag_IsPointer | MemberFlag_IsArray)) ? 0 : ReflectionFindType(member->meta_type);
	return type && (type->flags & TypeFlag_IsStruct) && !SerializerIsText(member->meta_type) && !SerializerIsInlineStruct(type);
}

/** The members of data that are not as in original. */
internal_f void
ActorDescWriteMemberDifferences(serializer_writer_t *writer, u32 meta_type, void *data, void *original)
{
	type_definition *type = ReflectionFindType(meta_type);
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		member_definition *member = SerializerMember(type, idx);
		if(SerializerMemberEqual(member, data, original))
		{
			continue;
		}
		if(ActorDescMemberIsBlock(member))
		{
			SerializerWriteBlockBegin(writer, member->name, 0);
			ActorDescWriteMemberDifferences(writer, member->meta_type, (u8*)data + member->offset, (u8*)original + member->offset);
			SerializerWriteBlockEnd(writer);
			continue;
		}
		SerializerWriteMember(writer, member, data);
	}
}

/** The members of data that are as in before become as in after. */
internal_f void
ActorDescFollowMembers(u32 meta_type, void *data, void *before, void *after)
{
	type_definition *type = ReflectionFindType(meta_type);
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		member_definition *member = SerializerMember(type, idx);
		if(SerializerMemberEqual(member, data, before))
		{
			SerializerCopyMember(member, data, after);
		}
		else if(ActorDescMemberIsBlock(member))
		{
			ActorDescFollowMembers(member->meta_type, (u8*)data + member->offset, (u8*)before + member->offset, (u8*)after + member->offset);
		}
	}
}

global_f void
ActorDescWriteDifferences(serializer_writer_t *writer, level_actor_desc_t *actor, level_actor_desc_t *actor_type)
{
	// What the type has and the actor does not. First: what comes next is found in what is left.
	for(u32 idx = 0;
		idx < actor_type->component_count;
		++idx)
	{
		u8 type = actor_type->components[idx].type;
		if(!ActorDescFindComponent(actor, type, ActorDescComponentNumber(actor_type, idx)))
		{
			SerializerWriteWordValue(writer, "without", ComponentFindType(type)->name);
		}
	}

	for(u32 idx = 0;
		idx < actor->component_count;
		++idx)
	{
		// Equal, it is not written; unless a later one of its type is: they are told apart by their order.
		b32 b_written = false;
		for(u32 later = idx;
			later < actor->component_count;
			++later)
		{
			b_written = b_written || ((actor->components[later].type == actor->components[idx].type) &&
			                          ActorDescComponentDiffers(actor, later, actor_type));
		}
		if(!b_written)
		{
			continue;
		}

		// Whole if the type does not have it, else only the members that are another.
		level_component_desc_t *component = &actor->components[idx];
		component_type_desc_t *type = ComponentFindType(component->type);
		level_component_desc_t *original = ActorDescFindComponent(actor_type, component->type, ActorDescComponentNumber(actor, idx));
		SerializerWriteBlockBegin(writer, "component", type->name);
		if(original)
		{
			ActorDescWriteMemberDifferences(writer, type->meta_type, component->data, original->data);
		}
		else
		{
			SerializerWriteMembers(writer, type->meta_type, component->data);
		}
		SerializerWriteBlockEnd(writer);
	}
}

/** A component at the end. False (logged) if there is no room. */
internal_f b32
ActorDescAddComponent(level_actor_desc_t *actor, level_component_desc_t *component)
{
	if(actor->component_count >= LEVEL_MAX_COMPONENTS_PER_ACTOR)
	{
		LOG(LogLevel, Error, "%s does not follow its type: it would have more than %u components", NameText(actor->name),
		    (u32)LEVEL_MAX_COMPONENTS_PER_ACTOR);
		return false;
	}
	actor->components[actor->component_count++] = *component;
	return true;
}

global_f b32
ActorDescFollowType(level_actor_desc_t *actor, level_actor_desc_t *before, level_actor_desc_t *after)
{
	level_actor_desc_t result = *actor;
	result.component_count = 0;

	// The components of the type, in its order.
	for(u32 idx = 0;
		idx < after->component_count;
		++idx)
	{
		level_component_desc_t *now = &after->components[idx];
		u32 number = ActorDescComponentNumber(after, idx);
		level_component_desc_t *was = ActorDescFindComponent(before, now->type, number);
		level_component_desc_t *own = ActorDescFindComponent(actor, now->type, number);
		if(!own)
		{
			// It is new in the type; or the type had it already, and this actor does without it.
			if(!was && !ActorDescAddComponent(&result, now))
			{
				return false;
			}
			continue;
		}

		// Its own, with the members that it had as the type.
		if(!ActorDescAddComponent(&result, own))
		{
			return false;
		}
		if(was)
		{
			ActorDescFollowMembers(ComponentFindType(now->type)->meta_type, result.components[result.component_count - 1].data, was->data, now->data);
		}
	}

	// The ones the type does not have now: gone with it if they were as in the type; its own ones stay.
	for(u32 idx = 0;
		idx < actor->component_count;
		++idx)
	{
		u8 type = actor->components[idx].type;
		u32 number = ActorDescComponentNumber(actor, idx);
		b32 b_was_the_types = ActorDescFindComponent(before, type, number) && !ActorDescComponentDiffers(actor, idx, before);
		if(!ActorDescFindComponent(after, type, number) && !b_was_the_types && !ActorDescAddComponent(&result, &actor->components[idx]))
		{
			return false;
		}
	}

	// The same components with the same values: nothing to do.
	b32 b_same = (result.component_count == actor->component_count);
	for(u32 idx = 0;
		b_same && (idx < result.component_count);
		++idx)
	{
		b_same = (result.components[idx].type == actor->components[idx].type) &&
		         SerializerMembersEqual(ComponentFindType(result.components[idx].type)->meta_type, result.components[idx].data,
		                                actor->components[idx].data);
	}
	if(b_same)
	{
		return false;
	}
	*actor = result;
	return true;
}
