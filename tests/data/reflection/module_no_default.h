/* Refused with -p: which one is the mode of a level that says none? */

MY_STRUCT(GameMode=Fight)
struct tests_fight_t
{
	u32 turn;
};

MY_STRUCT(GameMode=Walk)
struct tests_walk_t
{
	u32 steps;
};
