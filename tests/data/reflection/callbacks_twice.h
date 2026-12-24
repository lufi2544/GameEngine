/* Read by the reflection tests: the same callback twice. */

MY_STRUCT(Component=Trap, Callbacks=(Begin, Begin))
struct tests_trap_t
{
	MY_PROPERTY()
	s32 damage;
};
