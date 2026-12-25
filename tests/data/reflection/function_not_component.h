/* Read by the reflection tests: a pointer to a struct that is not a component. */

MY_STRUCT()
struct tests_plain_t
{
	MY_PROPERTY()
	s32 value;
};

MY_FUNCTION()
internal_f void
TestsBad(tests_plain_t *plain);
