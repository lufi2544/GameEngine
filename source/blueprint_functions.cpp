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
SpriteSetMirrored(blueprint_call_t *call, sprite_component_t *sprite, bool b_mirrored)
{
	SpriteActorSetMirrored(SUBSYSTEM(call->shared_data, ActorManager), call->actor, b_mirrored);
}

global_f b32
SpriteIsMirrored(blueprint_call_t *call, sprite_component_t *sprite)
{
	return sprite->b_mirrored;
}
