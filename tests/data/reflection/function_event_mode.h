/* Read by the reflection tests: an event of a game mode that asks for an actor and not for the state of its mode. */

MY_STRUCT(GameMode=Battle)
struct tests_battle_t
{
	s32 turn;
};

MY_FUNCTION(Event, GameMode=Battle)
internal_f u32
TestsBad(engine_shared_data_t *shared_data, actor_t *actor);
