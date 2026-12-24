/* Read by the reflection tests: a game's component and its game mode. */

MY_STRUCT(Component=Trap, Callbacks=(Begin, Update))
struct tests_trap_t
{
	MY_PROPERTY()
	s32 damage;
};

MY_STRUCT(GameMode=Battle, Callbacks=(Begin, End))
struct tests_battle_t
{
	void *anything; // not reflected: it can have what it wants
};
