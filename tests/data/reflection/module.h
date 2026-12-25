/* Read by the reflection tests: a game with two modes, one the default, and only an event for its blueprints. */

MY_STRUCT(GameMode=Fight)
struct tests_fight_t
{
	u32 turn;
};

MY_STRUCT(GameMode=Walk, Default, Callbacks=(Begin))
struct tests_walk_t
{
	u32 steps;
};
