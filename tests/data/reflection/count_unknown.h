/* Read by the reflection tests: count= is gone (a pointer is never a list: a collection is a fixed array). */

MY_STRUCT()
struct tests_bad_t
{
	MY_PROPERTY(count=value_count)
	u32 *values;

	MY_PROPERTY()
	u32 value_count;
};
