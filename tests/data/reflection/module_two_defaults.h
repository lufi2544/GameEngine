/* Refused with -p: there is one default mode. */

MY_STRUCT(GameMode=Fight, Default)
struct tests_fight_t
{
	u32 turn;
};

MY_STRUCT(GameMode=Walk, Default)
struct tests_walk_t
{
	u32 steps;
};
