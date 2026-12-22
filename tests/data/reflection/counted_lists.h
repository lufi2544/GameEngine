/* Read by the reflection tests (test_reflection.cpp) with the tool itself: never compiled. Lists with MY_PROPERTY(count=...). */

MY_STRUCT()
struct tests_line_t
{
	MY_PROPERTY()
	u32 value;
};

MY_STRUCT()
struct tests_lists_t
{
	MY_PROPERTY(count=line_count)
	tests_line_t *lines;

	MY_PROPERTY()
	u32 line_count;

	// Its count before it: the order does not matter.
	MY_PROPERTY()
	u32 id_count;

	MY_PROPERTY(count=id_count)
	u32 *ids;

	// A pointer with no count is only a pointer.
	MY_PROPERTY()
	f32 *loose;
};
