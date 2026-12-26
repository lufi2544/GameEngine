/* Read by the reflection tests: functions marked MY_FUNCTION. What they ask for comes after the ones that use it. */

/* Takes health
 * away, "for real". */
MY_FUNCTION()
internal_f void
TestsHealthDamage(engine_shared_data_t *shared_data, actor_t *actor, tests_health_t *health, s32 amount, enum_tests_damage damage);

// Whether it is
// still alive.
MY_FUNCTION()
global_f b32 TestsHealthIsAlive(tests_health_t *health);

MY_FUNCTION()
internal_f enum_tests_damage
TestsHealthWeakness(tests_health_t *health);

MY_FUNCTION(Required=(b))
internal_f s32
TestsAdd(s32 a, s32 b);

MY_FUNCTION(Title="Do \"nothing\" (at all), or more")
internal_f void
TestsNothing();

MY_FUNCTION(Category=Player)
internal_f s32
TestsBattleTurn(tests_state_t *state, tests_battle_t *battle);

MY_FUNCTION(Latent)
b32
TestsWait(blueprint_call_t *call, tests_state_t *state, f32 seconds)
{
	return true;
}

MY_FUNCTION(Assets=(third=Card))
internal_f void
TestsCardsMix(tests_state_t *state, tests_card_t *first, tests_card_t *second, s32 times, soft_asset_t third, soft_asset_t any);

MY_FUNCTION(Event)
internal_f u32
TestsOnStep(engine_shared_data_t *shared_data, actor_t *actor, u32 step);

MY_FUNCTION(Event, Component=Health, Implementation)
internal_f u32
TestsOnHit(engine_shared_data_t *shared_data, actor_t *actor, s32 amount);

MY_FUNCTION(Event, DataAsset=Card)
internal_f u32
TestsOnPlayed(engine_shared_data_t *shared_data, actor_t *actor, tests_card_t *card);

MY_FUNCTION(Event, GameMode=Battle, Implementation)
internal_f u32
TestsOnWon(engine_shared_data_t *shared_data, tests_battle_t *battle, s32 turns);

/* Does something, and gives how much is left. */
MY_FUNCTION(Action)
internal_f s32
TestsHealthTake(tests_health_t *health, s32 amount);

internal_f void
TestsNotMarked(blueprint_call_t *call, void *anything);

MY_STRUCT()
struct soft_asset_t
{
	MY_PROPERTY()
	u32 path;
};

MY_STRUCT(Component=Health)
struct tests_health_t
{
	MY_PROPERTY()
	s32 max_health;
};

MY_STRUCT(DataAsset=Card)
struct tests_card_t
{
	MY_PROPERTY()
	soft_asset_t blueprint;
};

MY_STRUCT(GameMode=Battle)
struct tests_battle_t
{
	void *anything;
};

MY_STRUCT(GameState)
struct tests_state_t
{
	void *anything; // not reflected: it can have what it wants
};

MY_ENUM()
enum enum_tests_damage : u32
{
	TestsDamage_Fire,
	TestsDamage_Ice,
};
