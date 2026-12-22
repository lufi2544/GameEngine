/* Read by the reflection tests: count= names a member that is not reflected (no MY_PROPERTY). */

MY_STRUCT()
struct tests_bad_t
{
	MY_PROPERTY(count=line_count)
	u32 *lines;

	u32 line_count;
};
