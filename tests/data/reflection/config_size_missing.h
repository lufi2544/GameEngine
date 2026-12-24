/* Read by the reflection tests: a ConfigSize name the file of sizes does not have. */

MY_STRUCT()
struct tests_bad_t
{
	MY_PROPERTY(ConfigSize)
	u32 values[TESTS_NOT_THERE_MAX];
};
