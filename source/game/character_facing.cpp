/* date = December 23rd 2026 */

/* character_facing.h. */

global_f enum_character_side
CharacterFacingSide(vec3_t direction, vec3_t right)
{
	f32 length = F32Sqrt(direction.x * direction.x + direction.z * direction.z);
	f32 side = direction.x * right.x + direction.z * right.z;
	if(side > length * CHARACTER_FACING_MIN_SIDE)
	{
		return CharacterSide_Right;
	}
	if(side < -length * CHARACTER_FACING_MIN_SIDE)
	{
		return CharacterSide_Left;
	}
	return CharacterSide_Same;
}

global_f void
CharacterFaceDirection(engine_shared_data_t *shared_data, actor_handle_t character, vec3_t direction)
{
	vec3_t right = {};
	vec3_t up = {};
	PlayerControllerScreenAxes(SUBSYSTEM(shared_data, PlayerController), &right, &up);
	enum_character_side side = CharacterFacingSide(direction, right);
	if(side != CharacterSide_Same)
	{
		SpriteActorSetMirrored(SUBSYSTEM(shared_data, ActorManager), character, side == CharacterSide_Left);
	}
}

global_f void
CharacterFacePoint(engine_shared_data_t *shared_data, actor_handle_t character, vec3_t point)
{
	actor_t *actor = ActorManagerFindActor(SUBSYSTEM(shared_data, ActorManager), character);
	if(!actor)
	{
		return;
	}
	vec3_t direction = { point.x - actor->transform.position.x, 0.0f, point.z - actor->transform.position.z };
	CharacterFaceDirection(shared_data, character, direction);
}
