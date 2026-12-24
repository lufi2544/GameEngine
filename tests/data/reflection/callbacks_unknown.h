/* Read by the reflection tests: a callback that is not one. */

MY_STRUCT(Component=Trap, Callbacks=(Begin, Updat))
struct tests_trap_t
{
	MY_PROPERTY()
	s32 damage;
};
