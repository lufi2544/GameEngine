/* Read by the reflection tests: two lists with one count. */

MY_STRUCT()
struct tests_bad_t
{
	MY_PROPERTY(count=item_count)
	u32 *items;

	MY_PROPERTY(count=item_count)
	f32 *weights;

	MY_PROPERTY()
	u32 item_count;
};
