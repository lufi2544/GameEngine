/* Read by the reflection tests: count= names a member that is not a u32. */

MY_STRUCT()
struct tests_bad_t
{
	MY_PROPERTY(count=line_count)
	u32 *lines;

	MY_PROPERTY()
	f32 line_count;
};
