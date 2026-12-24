/* Read by the reflection tests: a Data Asset has no callbacks. */

MY_STRUCT(DataAsset=Trap, Callbacks=(Begin))
struct tests_trap_t
{
	MY_PROPERTY()
	s32 damage;
};
