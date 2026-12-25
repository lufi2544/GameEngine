/* The game's components: what an actor can have, added in the Inspector and saved in the level. To make another one, a struct like this and
 * its functions in game_components.cpp; then Build game (F10). */

/* It turns by itself while the game runs. */
MY_STRUCT(Component=Spin, Callbacks=(Update))
struct spin_component_t
{
	MY_PROPERTY()
	f32 degrees_per_second;
};

/////////////
/// What a blueprint can do with them (blueprint_types.h): each function is a box in its editor

/** How fast it turns from now on, in degrees per second. */
MY_FUNCTION(Title="Change how fast it spins")
internal_f void
SpinSetSpeed(spin_component_t *spin, f32 degrees_per_second);
