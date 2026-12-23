/* Read by the reflection tests: fixed arrays, of a number, of a constant of the code and of a size of the file of sizes (ConfigSize). */

MY_STRUCT()
struct tests_point_t
{
	MY_PROPERTY()
	s32 x;
};

MY_STRUCT()
struct tests_arrays_t
{
	MY_PROPERTY()
	f32 weights[5];

	MY_PROPERTY()
	tests_point_t points[ TESTS_POINTS_MAX ];

	MY_PROPERTY(ConfigSize)
	u32 cards[TESTS_CARDS_MAX];

	MY_PROPERTY()
	u32 after;
};
