/* date = December 17th 2026 */

/** Gives the sprite to the renderer, which makes its proxy or updates the one it has: the drawing its actor's animation
 * says, or its own texture. False if there is nothing to draw. */
internal_f b32
SpriteComponentSend(engine_shared_data_t *shared_data, actor_t *actor, sprite_component_t *sprite)
{
	string_t *texture_file = 0;
	animation_cell_t cell = {};
	if(!AnimationsManagerActorDrawing(SUBSYSTEM(shared_data, AnimationsManager), actor, &texture_file, &cell))
	{
		if(!sprite->texture_name)
		{
			LOG(LogActor, Warning, "Sprite on actor %u without texture_name: not drawn", actor->id);
			return false;
		}
		texture_file = AssetRegistrySource(SUBSYSTEM(shared_data, AssetRegistry), sprite->texture_name, AssetType_Texture);
		if(!texture_file)
		{
			return false; // AssetSource says why
		}
	}

	// The actor's position is the sprite's feet.
	RendererSetSprite(sprite, AssetManagerTexture(SUBSYSTEM(shared_data, AssetManager), texture_file), cell, actor->transform.position,
	                  ActorEntityId(actor));
	return true;
}

global_f void
SpritesRefresh(engine_shared_data_t *shared_data, actor_t *actor)
{
	SCRATCH_ARENA(&g_memory.transient);
	u32 sprite_count = 0;
	sprite_component_t **sprites = ACTOR_FIND_COMPONENTS(temp_arena, actor, Sprite, &sprite_count);
	for(u32 sprite_idx = 0;
		sprite_idx < sprite_count;
		++sprite_idx)
	{
		sprite_component_t *sprite = sprites[sprite_idx];
		if(!SpriteComponentSend(shared_data, actor, sprite))
		{
			RendererDestroySprite(sprite); // the last drawing of an animation it does not have any more
		}
	}
}

callback_f void
sprite_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	SpriteComponentSend(shared_data, actor, (sprite_component_t*)component);
}

callback_f void
sprite_component_t_OnDestroy(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	RendererDestroySprite((sprite_component_t*)component);
}

callback_f void
sprite_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	// Texture and height go to the same proxy (or make it, if the old texture never gave one).
	SpriteComponentSend(shared_data, actor, (sprite_component_t*)component);
}

callback_f void
sprite_component_t_OnTransform(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	// Only the position: a billboard always faces the camera and its size is its height (actor scale is ignored).
	RendererSetSpriteFeet((sprite_component_t*)component, actor->transform.position);
}
