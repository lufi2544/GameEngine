/* Read by the reflection tests: two pointers of the same kind. */

MY_STRUCT(Component=One)
struct tests_one_t
{
	MY_PROPERTY()
	s32 value;
};

MY_STRUCT(Component=Two)
struct tests_two_t
{
	MY_PROPERTY()
	s32 value;
};

MY_FUNCTION()
internal_f void
TestsBad(tests_one_t *one, tests_two_t *two);
