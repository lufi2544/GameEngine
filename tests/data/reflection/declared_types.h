/* Read by the reflection tests: structs that declare types (MY_STRUCT(Component=...), MY_STRUCT(DataAsset=...)), and one that does not. */

MY_STRUCT(Component=Health)
struct tests_health_t
{
	MY_PROPERTY()
	s32 max_health;
};

MY_STRUCT()
struct tests_plain_t
{
	MY_PROPERTY()
	u32 value;
};

MY_STRUCT(DataAsset=Card)
struct tests_card_t
{
	MY_PROPERTY()
	u32 cost;
};
