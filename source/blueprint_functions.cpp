/* date = December 24th 2026 */

global_f b32
WaitSeconds(blueprint_call_t *call, f32 seconds)
{
	return call->seconds >= seconds;
}

global_f void
LevelChange(engine_shared_data_t *shared_data, name_t level)
{
	PlayerControllerGoToLevel(shared_data, NameText(level)); // it says why not
}

global_f void
GameModeChange(engine_shared_data_t *shared_data, soft_asset_t mode)
{
	GameModeManagerRequestAsset(SUBSYSTEM(shared_data, GameModeManager), mode); // it says why not
}

global_f void
GameQuit(engine_shared_data_t *shared_data)
{
	GameModuleAskQuit(SUBSYSTEM(shared_data, GameModule));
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
	BlueprintManagerReport(SUBSYSTEM(shared_data, BlueprintManager), LogVerbosity_Warning, "the actor's animation has no state %s", NameText(state));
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

global_f widget_handle_t
PropertyGetWidget(blueprint_memory_t *memory, name_t property)
{
	return *(widget_handle_t*)BlueprintMemoryValue(memory, property);
}

global_f void
PropertySetWidget(blueprint_memory_t *memory, name_t property, widget_handle_t value)
{
	*(widget_handle_t*)BlueprintMemoryValue(memory, property) = value;
}

/// Its lists: the elements are 4 bytes each, a number or an actor, and are compared as they are.

internal_f void
BlueprintKeptAdd(blueprint_memory_value_t *kept, u32 element)
{
	if(kept->value == ArrayCount(kept->elements))
	{
		LOG(LogBlueprint, Warning, "%s is full, that one is not in it: %u at most (BLUEPRINT_KEPT_MAX)", NameText(kept->name), BLUEPRINT_KEPT_MAX);
		return;
	}
	kept->elements[kept->value++] = element;
}

/** The ones that are this one go; the rest close up, in their order. */
internal_f void
BlueprintKeptTake(blueprint_memory_value_t *kept, u32 element)
{
	u32 left = 0;
	for(u32 idx = 0;
		idx < kept->value;
		++idx)
	{
		if(kept->elements[idx] != element)
		{
			kept->elements[left++] = kept->elements[idx];
		}
	}
	kept->value = left;
}

internal_f b32
BlueprintKeptHas(blueprint_memory_value_t *kept, u32 element)
{
	for(u32 idx = 0;
		idx < kept->value;
		++idx)
	{
		if(kept->elements[idx] == element)
		{
			return true;
		}
	}
	return false;
}

/** The actors that are not in the level any more go from it. */
internal_f void
BlueprintKeptDropGone(engine_shared_data_t *shared_data, blueprint_memory_value_t *kept)
{
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	u32 left = 0;
	for(u32 idx = 0;
		idx < kept->value;
		++idx)
	{
		if(ActorManagerActorIsAlive(actor_manager, { kept->elements[idx] }))
		{
			kept->elements[left++] = kept->elements[idx];
		}
	}
	kept->value = left;
}

global_f blueprint_numbers_t
PropertyGetNumbers(blueprint_memory_t *memory, name_t property)
{
	blueprint_memory_value_t *kept = BlueprintMemoryFind(memory, property);
	blueprint_numbers_t list = {};
	list.numbers_count = (u32)kept->value;
	bytes_copy(list.numbers, kept->elements, kept->value * sizeof(s32));
	return list;
}

global_f void
PropertyListAddNumber(blueprint_memory_t *memory, name_t property, s32 value)
{
	BlueprintKeptAdd(BlueprintMemoryFind(memory, property), (u32)value);
}

global_f void
PropertyListTakeNumber(blueprint_memory_t *memory, name_t property, s32 value)
{
	BlueprintKeptTake(BlueprintMemoryFind(memory, property), (u32)value);
}

global_f b32
PropertyListHasNumber(blueprint_memory_t *memory, name_t property, s32 value)
{
	return BlueprintKeptHas(BlueprintMemoryFind(memory, property), (u32)value);
}

global_f void
PropertyListEmptyNumbers(blueprint_memory_t *memory, name_t property)
{
	BlueprintMemoryFind(memory, property)->value = 0;
}

global_f blueprint_actors_t
PropertyGetActors(engine_shared_data_t *shared_data, blueprint_memory_t *memory, name_t property)
{
	blueprint_memory_value_t *kept = BlueprintMemoryFind(memory, property);
	BlueprintKeptDropGone(shared_data, kept);
	blueprint_actors_t list = {};
	bytes_copy(list.actors, kept->elements, kept->value * sizeof(actor_handle_t));
	return list;
}

global_f void
PropertyListAddActor(engine_shared_data_t *shared_data, blueprint_memory_t *memory, name_t property, actor_handle_t value)
{
	// Nobody is not somebody to remember.
	blueprint_memory_value_t *kept = BlueprintMemoryFind(memory, property);
	BlueprintKeptDropGone(shared_data, kept);
	if(!ActorHandleEqual(value, ACTOR_HANDLE_NONE) && !BlueprintKeptHas(kept, value.value))
	{
		BlueprintKeptAdd(kept, value.value);
	}
}

global_f void
PropertyListTakeActor(blueprint_memory_t *memory, name_t property, actor_handle_t value)
{
	BlueprintKeptTake(BlueprintMemoryFind(memory, property), value.value);
}

global_f b32
PropertyListHasActor(blueprint_memory_t *memory, name_t property, actor_handle_t value)
{
	return BlueprintKeptHas(BlueprintMemoryFind(memory, property), value.value);
}

global_f void
PropertyListEmptyActors(blueprint_memory_t *memory, name_t property)
{
	BlueprintMemoryFind(memory, property)->value = 0;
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
		BlueprintManagerReport(SUBSYSTEM(shared_data, BlueprintManager), LogVerbosity_Error, "there is no component %s", name);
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
			BlueprintManagerReport(SUBSYSTEM(shared_data, BlueprintManager), LogVerbosity_Warning, "more than %u actors with %s, the rest are not in the list (BLUEPRINT_ACTORS_MAX)",
			                       BLUEPRINT_ACTORS_MAX, name);
			break;
		}
		list.actors[count++] = alive[idx];
	}
	return list;
}

global_f actor_handle_t
ActorWithTag(engine_shared_data_t *shared_data, name_t tag)
{
	actor_handle_t found = ActorManagerFindActorByTag(SUBSYSTEM(shared_data, ActorManager), tag);
	if(!ActorManagerActorIsAlive(SUBSYSTEM(shared_data, ActorManager), found))
	{
		BlueprintManagerReport(SUBSYSTEM(shared_data, BlueprintManager), LogVerbosity_Warning, "no actor of the level has the tag %s", NameText(tag));
	}
	return found;
}

global_f actor_list_t
ActorsWithTag(engine_shared_data_t *shared_data, name_t tag)
{
	actor_list_t list = {};
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	SCRATCH_ARENA(&g_memory.transient);
	u32 alive_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &alive_count);
	u32 count = 0;
	for(u32 idx = 0;
		idx < alive_count;
		++idx)
	{
		if(!ActorHasTag(ActorManagerFindActor(actor_manager, alive[idx]), tag))
		{
			continue;
		}
		if(count == ArrayCount(list.actors))
		{
			BlueprintManagerReport(SUBSYSTEM(shared_data, BlueprintManager), LogVerbosity_Warning, "more than %u actors with %s, the rest are not in the list (BLUEPRINT_ACTORS_MAX)",
			                       BLUEPRINT_ACTORS_MAX, NameText(tag));
			break;
		}
		list.actors[count++] = alive[idx];
	}
	return list;
}

global_f b32
ActorTagIs(actor_t *actor, name_t tag)
{
	return ActorHasTag(actor, tag);
}

global_f void
ActorTagAdd(engine_shared_data_t *shared_data, actor_t *actor, name_t tag)
{
	ActorManagerActorAddTag(SUBSYSTEM(shared_data, ActorManager), actor->handle, tag);
}

global_f void
ActorTagTake(engine_shared_data_t *shared_data, actor_t *actor, name_t tag)
{
	ActorManagerActorRemoveTag(SUBSYSTEM(shared_data, ActorManager), actor->handle, tag);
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

global_f b32
OnlyOnce(engine_shared_data_t *shared_data, blueprint_memory_t *memory)
{
	// Its box, among the ones that were done already.
	blueprint_manager_t *blueprint_manager = SUBSYSTEM(shared_data, BlueprintManager);
	u32 node = blueprint_manager->at.node;
	for(u32 idx = 0;
		idx < ArrayCount(memory->done_once);
		++idx)
	{
		if(memory->done_once[idx] == node)
		{
			return false;
		}
		if(memory->done_once[idx] == 0)
		{
			memory->done_once[idx] = node;
			return true;
		}
	}
	BlueprintManagerReport(blueprint_manager, LogVerbosity_Error, "more than %u boxes like this one in a blueprint: it is never the first time (BLUEPRINT_ONCE_MAX)", BLUEPRINT_ONCE_MAX);
	return false;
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

global_f s32
Divide(engine_shared_data_t *shared_data, s32 a, s32 b)
{
	if(b == 0)
	{
		BlueprintManagerReport(SUBSYSTEM(shared_data, BlueprintManager), LogVerbosity_Error, "it divides by 0: it gives 0");
		return 0;
	}
	return (s32)((s64)a / b); // in 64 bits: the lowest number by -1 does not fit in 32
}

global_f f32
AddFloat(f32 a, f32 b)
{
	return a + b;
}

global_f f32
SubtractFloat(f32 a, f32 b)
{
	return a - b;
}

global_f f32
DivideFloat(engine_shared_data_t *shared_data, f32 a, f32 b)
{
	if(b == 0.0f)
	{
		BlueprintManagerReport(SUBSYSTEM(shared_data, BlueprintManager), LogVerbosity_Error, "it divides by 0: it gives 0");
		return 0.0f;
	}
	return a / b;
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

global_f b32
IsGreaterFloat(f32 a, f32 b)
{
	return a > b;
}

global_f b32
IsLessFloat(f32 a, f32 b)
{
	return a < b;
}

global_f bool
BothYes(bool a, bool b)
{
	return a && b;
}

global_f bool
AnyYes(bool a, bool b)
{
	return a || b;
}

global_f bool
Opposite(bool b_value)
{
	return !b_value;
}
