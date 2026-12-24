/* Read by the reflection tests: ConfigSize on something that is not an array. */

MY_STRUCT()
struct tests_bad_t
{
	MY_PROPERTY(ConfigSize)
	u32 value;
};
