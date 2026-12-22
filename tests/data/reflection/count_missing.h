/* Read by the reflection tests: count= names a member the struct does not have. */

MY_STRUCT()
struct tests_bad_t
{
	MY_PROPERTY(count=line_count)
	u32 *lines;
};
