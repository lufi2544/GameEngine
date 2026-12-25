/* date = December 24th 2026 */

global_f b32
WaitSeconds(blueprint_call_t *call, f32 seconds)
{
	return call->seconds >= seconds;
}

global_f void
LevelChange(engine_shared_data_t *shared_data, name_t level)
{
	LevelRequestChange(shared_data, NameText(level)); // it says why not
}

global_f void
ActorDestroy(engine_shared_data_t *shared_data, actor_t *actor)
{
	ActorManagerDestroyActor(SUBSYSTEM(shared_data, ActorManager), actor->handle);
}

global_f actor_handle_t
Self(actor_t *actor)
{
	return actor->handle;
}

global_f void
AnimationSetState(engine_shared_data_t *shared_data, actor_t *actor, animation_component_t *animation, name_t state)
{
	// Its number, which is what an animation is asked by.
	animations_manager_t *animations_manager = SUBSYSTEM(shared_data, AnimationsManager);
	animation_t *asset = AnimationsManagerAnimationOf(animations_manager, animation->handle);
	for(u32 idx = 0;
		asset && (idx < asset->state_count);
		++idx)
	{
		if(NameEquals(asset->states[idx].name, state))
		{
			AnimationsManagerActorSetState(animations_manager, SUBSYSTEM(shared_data, ActorManager), actor->handle, asset->states[idx].id);
			return;
		}
	}
	LOG(LogBlueprint, Warning, "AnimationSetState: the actor's animation has no state %s", NameText(state));
}

global_f void
SpriteSetMirrored(engine_shared_data_t *shared_data, actor_t *actor, sprite_component_t *sprite, bool b_mirrored)
{
	SpriteActorSetMirrored(SUBSYSTEM(shared_data, ActorManager), actor->handle, b_mirrored);
}

global_f b32
SpriteIsMirrored(sprite_component_t *sprite)
{
	return sprite->b_mirrored;
}

/////////////////////////////
/// ITS PROPERTIES

global_f s32
PropertyGetNumber(blueprint_memory_t *memory, name_t property)
{
	return *(s32*)BlueprintMemoryValue(memory, property);
}

global_f void
PropertySetNumber(blueprint_memory_t *memory, name_t property, s32 value)
{
	*(s32*)BlueprintMemoryValue(memory, property) = value;
}

global_f void
PropertyAddNumber(blueprint_memory_t *memory, name_t property, s32 amount)
{
	*(s32*)BlueprintMemoryValue(memory, property) += amount;
}

global_f f32
PropertyGetDecimal(blueprint_memory_t *memory, name_t property)
{
	return *(f32*)BlueprintMemoryValue(memory, property);
}

global_f void
PropertySetDecimal(blueprint_memory_t *memory, name_t property, f32 value)
{
	*(f32*)BlueprintMemoryValue(memory, property) = value;
}

global_f bool
PropertyGetYesNo(blueprint_memory_t *memory, name_t property)
{
	return *(bool*)BlueprintMemoryValue(memory, property);
}

global_f void
PropertySetYesNo(blueprint_memory_t *memory, name_t property, bool b_value)
{
	*(bool*)BlueprintMemoryValue(memory, property) = b_value;
}

global_f actor_handle_t
PropertyGetActor(blueprint_memory_t *memory, name_t property)
{
	return *(actor_handle_t*)BlueprintMemoryValue(memory, property);
}

global_f void
PropertySetActor(blueprint_memory_t *memory, name_t property, actor_handle_t value)
{
	*(actor_handle_t*)BlueprintMemoryValue(memory, property) = value;
}

/////////////////////////////
/// LISTS

global_f actor_list_t
ActorsWith(engine_shared_data_t *shared_data, name_t component)
{
	actor_list_t list = {};
	char *name = NameIsNone(component) ? (char*)"" : NameText(component);
	component_type_desc_t *type = ComponentFindTypeByName(name, cstr_size(name));
	if(!type)
	{
		LOG(LogBlueprint, Error, "ActorsWith: there is no component %s", name);
		return list;
	}
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	SCRATCH_ARENA(&g_memory.transient);
	u32 alive_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &alive_count);
	u32 count = 0;
	for(u32 idx = 0;
		idx < alive_count;
		++idx)
	{
		if(!ActorFindComponent(ActorManagerFindActor(actor_manager, alive[idx]), type->type))
		{
			continue;
		}
		if(count == ArrayCount(list.actors))
		{
			LOG(LogBlueprint, Warning, "ActorsWith: more than %u actors with %s, the rest are not in the list (BLUEPRINT_ACTORS_MAX)", BLUEPRINT_ACTORS_MAX, name);
			break;
		}
		list.actors[count++] = alive[idx];
	}
	return list;
}

global_f s32
ListCount(blueprint_list_t list)
{
	return (s32)list.count;
}

global_f b32
ListIsEmpty(blueprint_list_t list)
{
	return list.count == 0;
}

/////////////////////////////
/// NUMBERS

global_f s32
Add(s32 a, s32 b)
{
	return (s32)((u32)a + (u32)b); // unsigned: one that does not fit goes round, and is not an error of the compiler's
}

global_f s32
Subtract(s32 a, s32 b)
{
	return (s32)((u32)a - (u32)b);
}

global_f s32
Multiply(s32 a, s32 b)
{
	return (s32)((u32)a * (u32)b);
}

global_f f32
AddFloat(f32 a, f32 b)
{
	return a + b;
}

global_f f32
MultiplyFloat(f32 a, f32 b)
{
	return a * b;
}

global_f f32
ToFloat(s32 value)
{
	return (f32)value;
}

global_f s32
RandomRange(engine_shared_data_t *shared_data, s32 from, s32 to)
{
	// Written the other way round, it is the same range. In 64 bits: from the lowest number to the highest one does not fit in 32.
	s64 low = (from < to) ? from : to;
	s64 high = (from < to) ? to : from;
	u32 random = BlueprintManagerRandom(SUBSYSTEM(shared_data, BlueprintManager));
	return (s32)(low + (s64)(random % (u64)(high - low + 1)));
}

global_f f32
RandomRangeFloat(engine_shared_data_t *shared_data, f32 from, f32 to)
{
	// 24 bits, the ones an f32 has: 0..1.
	u32 random = BlueprintManagerRandom(SUBSYSTEM(shared_data, BlueprintManager)) >> 8;
	return from + (to - from) * ((f32)random / (f32)0xFFFFFF);
}

global_f b32
IsTrue(bool b_value)
{
	return b_value;
}

global_f b32
IsGreater(s32 a, s32 b)
{
	return a > b;
}

global_f b32
IsLess(s32 a, s32 b)
{
	return a < b;
}

global_f b32
IsEqual(s32 a, s32 b)
{
	return a == b;
}
