/* Read by the reflection tests: a Data Asset said to be a component. */

MY_STRUCT(DataAsset=Card)
struct tests_card_t
{
	MY_PROPERTY()
	soft_asset_t blueprint;
};

MY_STRUCT()
struct soft_asset_t
{
	MY_PROPERTY()
	u32 path;
};

MY_FUNCTION(Event, Component=Card)
internal_f u32
TestsBad(engine_shared_data_t *shared_data, actor_t *actor);
