/* date = December 24th 2026 */

global_f b32
WaitSeconds(blueprint_call_t *call, f32 seconds)
{
	return call->seconds >= seconds;
}

global_f void
LevelChange(blueprint_call_t *call, name_t level)
{
	LevelRequestChange(call->shared_data, NameText(level)); // it says why not
}

global_f void
ActorDestroy(blueprint_call_t *call)
{
	ActorManagerDestroyActor(SUBSYSTEM(call->shared_data, ActorManager), call->actor);
}

global_f void
AnimationSetState(blueprint_call_t *call, animation_component_t *animation, name_t state)
{
	// Its number, which is what an animation is asked by.
	animations_manager_t *animations_manager = SUBSYSTEM(call->shared_data, AnimationsManager);
	animation_t *asset = AnimationsManagerAnimationOf(animations_manager, animation->handle);
	for(u32 idx = 0;
		asset && (idx < asset->state_count);
		++idx)
	{
		if(NameEquals(asset->states[idx].name, state))
		{
			AnimationsManagerActorSetState(animations_manager, SUBSYSTEM(call->shared_data, ActorManager), call->actor, asset->states[idx].id);
			return;
		}
	}
	LOG(LogBlueprint, Warning, "AnimationSetState: the actor's animation has no state %s", NameText(state));
}

global_f void
SpriteSetMirrored(blueprint_call_t *call, sprite_component_t *sprite, bool b_mirrored)
{
	SpriteActorSetMirrored(SUBSYSTEM(call->shared_data, ActorManager), call->actor, b_mirrored);
}

global_f b32
SpriteIsMirrored(blueprint_call_t *call, sprite_component_t *sprite)
{
	return sprite->b_mirrored;
}

/////////////////////////////
/// NUMBERS

global_f s32
Add(blueprint_call_t *call, s32 a, s32 b)
{
	return (s32)((u32)a + (u32)b); // unsigned: one that does not fit goes round, and is not an error of the compiler's
}

global_f s32
Subtract(blueprint_call_t *call, s32 a, s32 b)
{
	return (s32)((u32)a - (u32)b);
}

global_f s32
Multiply(blueprint_call_t *call, s32 a, s32 b)
{
	return (s32)((u32)a * (u32)b);
}

global_f f32
AddFloat(blueprint_call_t *call, f32 a, f32 b)
{
	return a + b;
}

global_f f32
MultiplyFloat(blueprint_call_t *call, f32 a, f32 b)
{
	return a * b;
}

global_f f32
ToFloat(blueprint_call_t *call, s32 value)
{
	return (f32)value;
}

global_f s32
RandomRange(blueprint_call_t *call, s32 from, s32 to)
{
	// Written the other way round, it is the same range. In 64 bits: from the lowest number to the highest one does not fit in 32.
	s64 low = (from < to) ? from : to;
	s64 high = (from < to) ? to : from;
	u32 random = BlueprintManagerRandom(SUBSYSTEM(call->shared_data, BlueprintManager));
	return (s32)(low + (s64)(random % (u64)(high - low + 1)));
}

global_f f32
RandomRangeFloat(blueprint_call_t *call, f32 from, f32 to)
{
	// 24 bits, the ones an f32 has: 0..1.
	u32 random = BlueprintManagerRandom(SUBSYSTEM(call->shared_data, BlueprintManager)) >> 8;
	return from + (to - from) * ((f32)random / (f32)0xFFFFFF);
}

global_f b32
IsGreater(blueprint_call_t *call, s32 a, s32 b)
{
	return a > b;
}

global_f b32
IsEqual(blueprint_call_t *call, s32 a, s32 b)
{
	return a == b;
}
