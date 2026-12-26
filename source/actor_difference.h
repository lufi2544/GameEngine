/* date = December 26th 2026 */

#ifndef ACTOR_DIFFERENCE_H
#define ACTOR_DIFFERENCE_H

/* An actor placed in a level is its type (an asset Actor) plus what it has different. Nobody writes down what was changed by hand: different
 * is what is not equal to the type, member by member of its components and of the structs inside them (an array or a vec3, whole). Its name and its transform are always
 * its own. In the level file (level_file.h):
 *   actor
 *   {
 *     based_on "../data/actors/enemy_wolf.asset"
 *     transform { ... }
 *     without Obstacle                 the type has it and this one does not
 *     component Unit { health 20 }     only the members that are different
 *     component DialogTrigger { ... }  the type does not have it: whole
 *   }
 * In memory (level_actor_desc_t, the live actor) it is always complete. A component is the one of the type with the same component type; if there
 * are several, the first with the first, the second with the second... */

/* The types a level names, each one read once. */
struct actor_type_t
{
	name_t path;
	level_actor_desc_t *desc; // 0 = it could not be read
	actor_type_t *next;
};

struct actor_types_t
{
	engine_shared_data_t *shared_data;
	arena_t *arena; // where they are kept
	actor_type_t *first;
};

/** What the asset Actor says, read the first time it is asked for. 0 (logged, once) if it cannot be read. */
global_f level_actor_desc_t*
ActorTypesFind(actor_types_t *actor_types, name_t path);

/** The component of this type number `number` (0 = the first one), 0 = there are not that many. */
global_f level_component_desc_t*
ActorDescFindComponent(level_actor_desc_t *actor, u8 component_type, u32 number);

/** Which one of its type the component idx is: 0 = the first one. */
global_f u32
ActorDescComponentNumber(level_actor_desc_t *actor, u32 idx);

/** What the actor has different from its type, as the lines of its block: `without`, and its components. */
global_f void
ActorDescWriteDifferences(serializer_writer_t *writer, level_actor_desc_t *actor, level_actor_desc_t *actor_type);

/** The type was `before` and it is `after` now: what the actor had the same as before becomes what it is after, and what it had different stays
 * (a value, a component more, a component less). False if nothing of it changes, or (logged) it would have too many components. */
global_f b32
ActorDescFollowType(level_actor_desc_t *actor, level_actor_desc_t *before, level_actor_desc_t *after);

#endif //ACTOR_DIFFERENCE_H
