/* date = December 23rd 2026 */
#pragma once

/* Which way the characters look. Every character's drawings look to the right of the screen (tools/gen_characters.py, and Kira's): one that
 * looks to the left is drawn mirrored (SpriteActorSetMirrored, the engine's). Only two ways: what goes straight up or down the screen
 * does not turn anybody. */

#define CHARACTER_FACING_MIN_SIDE 0.1f // of a direction, how much of it has to go sideways on the screen to turn whoever looks there

enum enum_character_side
{
	CharacterSide_Same, // (almost) straight up or down the screen, or nowhere: as it was
	CharacterSide_Right,
	CharacterSide_Left,
};

/** The side of the screen a direction on the ground goes to. right: the screen's right on the ground, unit. */
global_f enum_character_side
CharacterFacingSide(vec3_t direction, vec3_t right);

/** The actor looks along a direction of the ground. */
global_f void
CharacterFaceDirection(engine_shared_data_t *shared_data, actor_handle_t character, vec3_t direction);

/** The actor looks at a point of the world. */
global_f void
CharacterFacePoint(engine_shared_data_t *shared_data, actor_handle_t character, vec3_t point);
