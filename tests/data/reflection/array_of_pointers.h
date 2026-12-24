/* Read by the reflection tests: an array of pointers. */

MY_STRUCT()
struct tests_bad_t
{
	MY_PROPERTY()
	u32 *values[4];
};
