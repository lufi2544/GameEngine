/* Read by the reflection tests: one struct, two types. */

MY_STRUCT(Component=Health, DataAsset=Card)
struct tests_bad_t
{
	MY_PROPERTY()
	u32 value;
};
