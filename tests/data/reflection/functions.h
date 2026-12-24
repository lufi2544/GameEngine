/* Read by the reflection tests: functions marked MY_FUNCTION. The component and the enum come after the ones that use them. */

/* Takes health
 * away, "for real". */
MY_FUNCTION()
internal_f void
TestsHealthDamage(blueprint_call_t *call, tests_health_t *health, s32 amount, enum_tests_damage damage);

// Whether it is
// still alive.
MY_FUNCTION()
global_f b32 TestsHealthIsAlive(blueprint_call_t *call, tests_health_t *health);

MY_FUNCTION()
internal_f enum_tests_damage
TestsHealthWeakness(blueprint_call_t *call, tests_health_t *health);

MY_FUNCTION(Wait)
b32
TestsWait(blueprint_call_t *call, f32 seconds)
{
	return true;
}

MY_FUNCTION(Event)
internal_f u32
TestsOnStep(blueprint_call_t *call, u32 step);

internal_f void
TestsNotMarked(blueprint_call_t *call, void *anything);

MY_STRUCT(Component=Health)
struct tests_health_t
{
	MY_PROPERTY()
	s32 max_health;
};

MY_ENUM()
enum enum_tests_damage : u32
{
	TestsDamage_Fire,
	TestsDamage_Ice,
};
