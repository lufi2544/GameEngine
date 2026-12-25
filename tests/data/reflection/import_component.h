/* Read by the reflection tests: a component is in a level, no text makes it. */

MY_STRUCT(Component=Trap, Import=(txt, traps))
struct tests_trap_t
{
	MY_PROPERTY()
	s32 damage;
};
