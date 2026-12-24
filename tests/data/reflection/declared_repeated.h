/* Read by the reflection tests: two structs, one type. */

MY_STRUCT(Component=Health)
struct tests_health_t
{
	MY_PROPERTY()
	u32 value;
};

MY_STRUCT(Component=Health)
struct tests_other_health_t
{
	MY_PROPERTY()
	u32 value;
};
