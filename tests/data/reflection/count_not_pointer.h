/* Read by the reflection tests: count= on something that is not a pointer. */

MY_STRUCT()
struct tests_bad_t
{
	MY_PROPERTY(count=value_count)
	u32 value;

	MY_PROPERTY()
	u32 value_count;
};
