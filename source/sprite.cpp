/* date = December 17th 2026 */

/** Gives the sprite to the renderer, which makes its proxy or updates the one it has. */
internal_f void
SpriteComponentSend(actor_t *actor, sprite_component_t *sprite)
{
	if(!sprite->texture_name)
	{
		LOG(LogActor, Warning, "Sprite on actor %u without texture_name: not drawn", actor->id);
		return;
	}
	string_t *texture_file = AssetSource(sprite->texture_name, AssetType_Texture);
	if(!texture_file)
	{
		return; // AssetSource says why
	}

	// The actor's position is the sprite's feet.
	RendererSetSprite(sprite, AssetManagerTexture(g_asset_manager, texture_file), actor->transform.position,
	                  ActorEntityId(actor));
}

callback_f void
sprite_component_t_OnAttached(actor_t *actor, void *component)
{
	SpriteComponentSend(actor, (sprite_component_t*)component);
}

callback_f void
sprite_component_t_OnDestroy(actor_t *actor, void *component)
{
	RendererDestroySprite((sprite_component_t*)component);
}

callback_f void
sprite_component_t_OnChanged(actor_t *actor, void *component)
{
	// Texture and height go to the same proxy (or make it, if the old texture never gave one).
	SpriteComponentSend(actor, (sprite_component_t*)component);
}

callback_f void
sprite_component_t_OnTransform(actor_t *actor, void *component)
{
	// Only the position: a billboard always faces the camera and its size is its height (actor scale is ignored).
	RendererSetSpriteFeet((sprite_component_t*)component, actor->transform.position);
}
