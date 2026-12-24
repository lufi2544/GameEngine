/* date = December 17th 2026 */

/** Takes its own texture (texture_name), and lets go of the one it held. On attach and on change: not every time it is sent
 * (that is every drawing of its animation). */
internal_f void
SpriteComponentTake(engine_shared_data_t *shared_data, sprite_component_t *sprite)
{
	u32 held = sprite->texture_handle;
	sprite->texture_handle = 0;
	name_t texture_file = !NameIsNone(sprite->texture_name) ?
		AssetRegistrySource(SUBSYSTEM(shared_data, AssetRegistry), sprite->texture_name, AssetType_Texture) : NAME_NONE; // none: it says why
	asset_manager_t *asset_manager = SUBSYSTEM(shared_data, AssetManager);
	if(!NameIsNone(texture_file) && asset_manager)
	{
		sprite->texture_handle = AssetManagerTexture(asset_manager, texture_file);
	}
	AssetManagerRelease(shared_data, AssetType_Texture, held);
}

/** Gives the sprite to the renderer, which makes its proxy or updates the one it has: the drawing its actor's animation
 * says (a texture its animation holds), or its own texture (that it holds). False if there is nothing to draw. */
internal_f b32
SpriteComponentSendToRenderer(engine_shared_data_t *shared_data, actor_t *actor, sprite_component_t *sprite)
{
	name_t texture_file = NAME_NONE;
	animation_cell_t cell = {};
	u32 texture = 0;
	if(AnimationsManagerActorDrawing(SUBSYSTEM(shared_data, AnimationsManager), actor, &texture_file, &cell))
	{
		texture = AssetManagerTextureFind(SUBSYSTEM(shared_data, AssetManager), texture_file);
	}
	else
	{
		if(NameIsNone(sprite->texture_name))
		{
			LOG(LogActor, Warning, "Sprite on actor %u without texture_name: not drawn", actor->id);
			return false;
		}
		texture = sprite->texture_handle;
	}
	if(texture == 0)
	{
		return false;
	}

	// The actor's position is the sprite's feet.
	RendererSetSprite(sprite, texture, cell, sprite->b_mirrored, actor->transform.position, ActorEntityId(actor));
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
		if(!SpriteComponentSendToRenderer(shared_data, actor, sprite))
		{
			RendererDestroySprite(sprite); // the last drawing of an animation it does not have any more
		}
	}
}

global_f b32
SpriteActorSetMirrored(actor_manager_t *actor_manager, actor_handle_t handle, b32 b_mirrored)
{
	actor_t *actor = actor_manager ? ActorManagerFindActor(actor_manager, handle) : 0;
	if(!actor)
	{
		LOG(LogActor, Warning, "SpriteActorSetMirrored: the handle names no actor (0x%08x)", handle.value);
		return false;
	}

	SCRATCH_ARENA(&g_memory.transient);
	u32 sprite_count = 0;
	sprite_component_t **sprites = ACTOR_FIND_COMPONENTS(temp_arena, actor, Sprite, &sprite_count);
	b32 b_changed = false;
	for(u32 sprite_idx = 0;
		sprite_idx < sprite_count;
		++sprite_idx)
	{
		// Any value that is not 0 is true: compared as such.
		if((sprites[sprite_idx]->b_mirrored != 0) != (b_mirrored != 0))
		{
			sprites[sprite_idx]->b_mirrored = (b_mirrored != 0);
			b_changed = true;
		}
	}

	// The renderer hears of it only when it changes: the game asks for it every frame.
	if(b_changed)
	{
		SpritesRefresh(actor_manager->shared_data, actor);
	}
	return sprite_count > 0;
}

callback_f void
sprite_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	SpriteComponentTake(shared_data, (sprite_component_t*)component);
	SpriteComponentSendToRenderer(shared_data, actor, (sprite_component_t*)component);
}

callback_f void
sprite_component_t_OnDestroy(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	sprite_component_t *sprite = (sprite_component_t*)component;
	RendererDestroySprite(sprite);
	AssetManagerRelease(shared_data, AssetType_Texture, sprite->texture_handle);
	sprite->texture_handle = 0;
}

callback_f void
sprite_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	// Texture and height go to the same proxy (or make it, if the old texture never gave one).
	SpriteComponentTake(shared_data, (sprite_component_t*)component);
	SpriteComponentSendToRenderer(shared_data, actor, (sprite_component_t*)component);
}

callback_f void
sprite_component_t_OnTransform(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	// Only the position: a billboard always faces the camera and its size is its height (actor scale is ignored).
	RendererSetSpriteFeet((sprite_component_t*)component, actor->transform.position);
}
