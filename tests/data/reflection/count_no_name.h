/* Read by the reflection tests: count with no member after it. */

MY_STRUCT()
struct tests_bad_t
{
	MY_PROPERTY(count)
	u32 *lines;

	MY_PROPERTY()
	u32 line_count;
};
