/* game_components.h. */

internal_f void
SpinOnUpdate(engine_context_t *context, spin_component_t *spin)
{
	transform_t transform = context->owner->transform;
	transform.rotation.y += spin->degrees_per_second * context->dt;
	ActorManagerActorSetTransform(SUBSYSTEM(context->shared_data, ActorManager), context->owner->handle, &transform);
}

internal_f void
SpinSetSpeed(spin_component_t *spin, f32 degrees_per_second)
{
	spin->degrees_per_second = degrees_per_second;
}
