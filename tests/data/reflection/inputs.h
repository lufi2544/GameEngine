/* Read by the reflection tests: a Data Asset with an Input, the event that is about an object of it, and a function that asks for one. */

MY_STRUCT()
struct soft_asset_t
{
	MY_PROPERTY()
	u32 value;
};

MY_STRUCT()
struct object_handle_t
{
	MY_PROPERTY()
	u32 value;
};

MY_STRUCT(DataAsset=Effect)
struct tests_effect_t
{
	MY_PROPERTY()
	soft_asset_t blueprint;

	MY_PROPERTY(Input)
	f32 strength;
};

MY_FUNCTION(Event, DataAsset=Effect)
global_f u32
OnTestsEffect(engine_shared_data_t *shared_data, actor_t *actor, tests_effect_t *effect, s32 times);

MY_FUNCTION()
global_f void
TestsEffectApply(engine_shared_data_t *shared_data, tests_effect_t *effect);
