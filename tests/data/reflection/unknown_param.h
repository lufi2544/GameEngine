/* Read by the reflection tests: a MY_PROPERTY parameter the tool does not know. */

MY_STRUCT()
struct tests_bad_t
{
	MY_PROPERTY(max_count=4)
	u32 value;
};
