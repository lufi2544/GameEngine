/* date = February 22nd 2026 8:15 pm */



struct scene_proxy_t;
struct actor_manager_t;

// TODO review alingment
struct actor_t
{	
	
	u32 id;
	b32 b_alive;            // created and not destroyed (actor_manager.h)
	string_t *name;         // optional label for people (editor, level file); 0 = none. Not an identity: can repeat
	transform_t transform;	
	
	component_memory_t *components;
	u32 components_num;
	u32 components_max;
	arena_t components_memory; // used to allocate any components related memory has 		
	
	// TODO As we remove components from the actor, we will need to add logic for making space for components, maybe deactivating/activating them? or just a set of components and then we just activate/deactivate as needed. 
	
};

transform_t GetActorTransform(actor_t *actor)
{
	return actor->transform;
}


/** The id the renderer knows this actor by (proxies, ID buffer). Never ENTITY_ID_NONE (0): actor ids start at 0. */
global_f u32
ActorEntityId(actor_t *actor)
{
	return actor->id + 1;
}

/** Moves the actor and everything drawn for it: each component reacts through its on_transform
 * (k_component_types), e.g. the mesh and sprite proxies of the render thread follow. Engine thread, while it owns
 * the mailbox. */
global_f void
ActorSetTransform(actor_t *actor, transform_t *transform);

callback_f void
ActorOnProxySet(void* actor);

internal_f void
ActorAttachComponent(actor_t *actor, void* to_add_component, u32 size, u8 type, component_attached_callback_t callback);


