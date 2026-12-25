/* Read by the reflection tests: an event of a Data Asset that has no blueprint. */

MY_STRUCT(DataAsset=Card)
struct tests_card_t
{
	MY_PROPERTY()
	s32 cost;
};

MY_FUNCTION(Event, DataAsset=Card)
internal_f u32
TestsBad(engine_shared_data_t *shared_data, actor_t *actor, tests_card_t *card);
