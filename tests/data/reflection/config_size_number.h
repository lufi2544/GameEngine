/* Read by the reflection tests: ConfigSize with a number between the brackets. */

MY_STRUCT()
struct tests_bad_t
{
	MY_PROPERTY(ConfigSize)
	u32 values[4];
};
