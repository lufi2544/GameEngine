/* date = December 20th 2026 */

/* "Controllable" (in the levels: component Controllable): the player controller may possess this actor (player_controller.h).
 * Only a mark: possessing is the engine's, and the game moves whoever is possessed (PlayerControllerPossessed). */

MY_STRUCT(Component=Controllable, Callbacks=(Changed, Destroy))
struct controllable_component_t
{
	u32 unused; // a mark: nothing to keep (a struct needs a member)
};
