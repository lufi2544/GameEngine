/* Read by the reflection tests: an array with nothing between its brackets. */

MY_STRUCT()
struct tests_bad_t
{
	MY_PROPERTY()
	u32 values[];
};
