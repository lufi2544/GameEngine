/* date = May 14th 2026 6:28 pm */



///// For now the approach is to follow a simple actor component based where the actors have a reference 
// to the memory of the components.


struct actor_t;


/* The callbacks get the engine's shared_data: the subsystems they use (the asset manager, the animations...), never from a
 * global. The actor manager passes its own (actor_manager_t::shared_data). */
struct engine_shared_data_t;
typedef void (*component_attached_callback_t)(engine_shared_data_t *shared_data, actor_t*, void*);
typedef void (*component_init_t)(void *component);
typedef void (*component_transform_callback_t)(engine_shared_data_t *shared_data, actor_t*, void*); // the actor moved
typedef void (*component_changed_callback_t)(engine_shared_data_t *shared_data, actor_t*, void*);   // its saved properties were edited
typedef void (*component_destroy_callback_t)(engine_shared_data_t *shared_data, actor_t*, void*);   // its actor is destroyed: let go of what it made

/* Everything needed to create a component from data (level files) without knowing its type: one entry per
 * enum_component_type (ComponentTypesInit, component.cpp), and the added ones. */
struct component_type_desc_t
{
	u8 type;                                   // enum_component_type
	char *name;                                // name in level files: component Mesh { ... }
	u32 meta_type;                             // reflection type of the component struct
	u32 size;
	component_init_t init;                     // writes the default values
	component_attached_callback_t on_attached;
	component_transform_callback_t on_transform; // 0 if the component does not care where the actor is
	component_changed_callback_t on_changed;     // makes an edit show (the renderer's copy); 0 = cannot be edited yet:
	                                             // the editor shows its properties read only
	component_destroy_callback_t on_destroy;     // lets go of what it made (proxies, GPU meshes); 0 = made nothing
};

/** Once, before any lookup: the engine's components whole, their generated rows (MY_STRUCT(Component=...)) and their callbacks. */
global_f void
ComponentTypesInit();

/** The engine's components and the added ones (a module's). 0 if there is no such type. */
global_f component_type_desc_t*
ComponentFindType(u8 type);

/** dest = a new component of this type: its init, or zeros (the game's have no default values). */
global_f void
ComponentTypeInit(component_type_desc_t *type, void *dest);

/** These component types are the added ones from now on (a module's: numbers from GAME_TYPE_FIRST, in number order). Not copied: whoever
 * adds them keeps them while they are added, and has checked them (numbers out of the added ones assert). */
global_f void
ComponentTypesAdd(component_type_desc_t *rows, u32 count);

/** No added component types: only the engine's. */
global_f void
ComponentTypesRemoveAdded();

/** Every component type, the engine's and then the added ones: idx < ComponentTypeCount(). For lists (the editor's Add
 * component). */
global_f u32
ComponentTypeCount();

global_f component_type_desc_t*
ComponentTypeAt(u32 idx);

/** dest = a new component of this type with src's saved values: defaults (init: runtime fields at 0) + the reflected
 * members of src. For copies that will be attached again (duplicating, the level snapshot): a raw copy would share
 * src's renderer proxies. */
global_f void
ComponentCopySaved(component_type_desc_t *type, void *dest, void *src);

/** By level file name ("Mesh", or the game's "Health"). Returns 0 if there is no such component. */
global_f component_type_desc_t*
ComponentFindTypeByName(char *name, u32 length);

/** A string property of a component that names an asset (a path): which type of asset it takes. */
struct component_asset_property_desc_t
{
	u32 component_type; // enum_component_type
	char *member_name;  // the reflected member (a name_t)
	u32 asset_type;     // enum_asset_type
};

/** The asset type a component's property takes (the editor assigns the selected asset to it), AssetType_None if the
 * property is not an asset. */
global_f u32
ComponentAssetPropertyType(u32 component_type, char *member_name);

global_f u32
ComponentAssetPropertyCount();

global_f component_asset_property_desc_t*
ComponentAssetProperty(u32 idx);

/** What this component has in that property (a path, maybe NAME_NONE). NAME_NONE too if the property is of another component type. */
global_f name_t
ComponentAssetPath(component_memory_t *component, component_asset_property_desc_t *property);


global_f component_memory_t 
CreateComponent(arena_t *_arena, u8 _type, u32 _size)
{
	component_memory_t result;
	result.type = _type;
	
	result.component = push_size(_arena, _size);
	
	return result;
}

global_f void* 
GetComponent(component_memory_t *_component, u8 _type)
{
	if(_type != _component->type)
	{
		return 0;
	}
	
	return _component->component;
}



global_f void 
AttachComponent(actor_t *actor, component_memory_t to_attach, component_attached_callback_t callback);

internal_f void
CreateComponent(arena_t *arena, u32 size);


#define GET_COMPONENT(component_mem, enum_type, type) \
(type*)GetComponent(component_mem, enum_type);

#define CREATE_COMPONENT(actor, type) \
(type*)push_size(arena, sizeof(type)) \
  

#define ATTACH_COMPONENT(manager, handle, compo_type, compo, compo_enum_type)\
ActorManagerActorAttachComponent(manager, handle, &compo, sizeof(compo_type), compo_enum_type, &GLUE(compo_type, _OnAttached))
