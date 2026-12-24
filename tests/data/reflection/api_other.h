/* Read by the reflection tests: functions the game can call. */

/** With a comment between. */
MY_GAME_API()
global_f u32
TestsZoo(actor_t *actor, char *name, u32 count);

global_f void
TestsNotForTheGame(u32 value);

MY_GAME_API()
global_f actor_t*
TestsAnimal();
