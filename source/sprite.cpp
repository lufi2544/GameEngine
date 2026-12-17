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
	RendererCreateSprite(sprite, actor->transform.position);
}
