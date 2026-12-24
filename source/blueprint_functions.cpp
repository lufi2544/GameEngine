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
