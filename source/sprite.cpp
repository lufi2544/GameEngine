/* date = December 17th 2026 */

callback_f void
sprite_component_t_OnAttached(actor_t *actor, void *component)
{
	sprite_component_t *sprite = (sprite_component_t*)component;
	if(!sprite->texture_name)
	{
		MAYORANA_LOG("Sprite on actor %u without texture_name: not drawn", actor->id);
		return;
	}

	// The actor's position is the sprite's feet.
	RendererSetSprite(sprite, actor->transform.position, ActorEntityId(actor));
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
	sprite_component_t *sprite = (sprite_component_t*)component;
	if(!sprite->texture_name)
	{
		MAYORANA_LOG("Sprite on actor %u without texture_name: not drawn", actor->id);
		return;
	}
	RendererSetSprite(sprite, actor->transform.position, ActorEntityId(actor));
}

callback_f void
sprite_component_t_OnTransform(actor_t *actor, void *component)
{
	// Only the position: a billboard always faces the camera and its size is its height (actor scale is ignored).
	RendererSetSpriteFeet((sprite_component_t*)component, actor->transform.position);
}
