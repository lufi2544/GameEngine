/* date = December 20th 2026 */

/* The game's own components: data in an actor, saved in the level and edited in the editor like the engine's ones. The engine
 * knows them by what GameTypes says (game.cpp), never by their structs. Only data: no game code runs for them in the editor.
 *
 * A new one: its number here + its struct (MY_STRUCT, MY_PROPERTY on what is saved) + its default values and its row in
 * k_game_component_types (game.cpp). Numbers at the end: a level only says its name, but the actors in memory keep the number. */

enum enum_game_component
{
	GameComponentType_Health = GAME_COMPONENT_TYPE_FIRST,
	GameComponentType_Unit,
	GameComponentType_BattleGrid,
	GameComponentType_Obstacle,
	GameComponentType_DialogTrigger,

	GameComponentType_End
};
static_assert(GameComponentType_End - GAME_COMPONENT_TYPE_FIRST <= GAME_COMPONENT_TYPES_MAX, "Too many game components");

/* Each component's struct by its name, for GAME_ACTOR_FIND_COMPONENT: as component_<Type>_t is for the engine's. */
struct health_component_t;
struct unit_component_t;
struct battle_grid_component_t;
struct obstacle_component_t;
struct dialog_trigger_component_t;
typedef health_component_t      game_component_Health_t;
typedef unit_component_t        game_component_Unit_t;
typedef battle_grid_component_t game_component_BattleGrid_t;
typedef obstacle_component_t    game_component_Obstacle_t;
typedef dialog_trigger_component_t game_component_DialogTrigger_t;

/** The first component of that game type of an actor, with its type (game_component_Health_t*...); 0 if it has none. */
#define GAME_ACTOR_FIND_COMPONENT(actor, name) ((game_component_##name##_t*)ActorFindComponent((actor), GameComponentType_##name))

/* How much a character can take. What it has left during a fight is the game's, not the component's (the level keeps the
 * starting value). */
MY_STRUCT()
struct health_component_t
{
	MY_PROPERTY() s32 max_health;
};

MY_ENUM()
enum enum_unit_team : u32
{
	UnitTeam_Player,
	UnitTeam_Enemy,

	UnitTeam_Num
};

/* The battle's cards (what each one does: k_cards, battle/battle_cards.h). A hero brings the ones its Unit says to the shared deck. */
MY_ENUM()
enum enum_card : u32
{
	Card_None,
	Card_Strike,  // a hard hit next to it
	Card_Snipe,   // a shot from far
	Card_Grenade, // a cross of tiles: every enemy in it
	Card_Shove,   // a hit that pushes
	Card_Patch,   // heals an ally (or itself)
	Card_Dash,    // it may walk again this turn

	Card_Num
};

#define UNIT_CARDS_MAX 4

/* A character that fights in a battle: whose side, how far it walks in a turn, its basic attack, and the cards it brings (heroes). */
MY_STRUCT()
struct unit_component_t
{
	MY_PROPERTY() enum_unit_team team;
	MY_PROPERTY() u32 move_range;   // tiles it may walk in a turn
	MY_PROPERTY() u32 attack_range; // tiles (counted along the grid) its basic attack reaches
	MY_PROPERTY() s32 attack_damage;
	MY_PROPERTY() enum_card card_0; // its cards in the shared deck (Card_None: none). Enemies have none
	MY_PROPERTY() enum_card card_1;
	MY_PROPERTY() enum_card card_2;
	MY_PROPERTY() enum_card card_3;
};

/* The board of a battle: its tile (0, 0) is where this actor is (on whole world units: a tile is 1 x 1, the editor's grid), and it
 * goes width tiles along x and depth along z. */
MY_STRUCT()
struct battle_grid_component_t
{
	MY_PROPERTY() u32 width;
	MY_PROPERTY() u32 depth;
};

/* What nobody walks through nor stands on: size_x x size_z tiles around where its actor is (a crate). */
MY_STRUCT()
struct obstacle_component_t
{
	MY_PROPERTY() u32 size_x;
	MY_PROPERTY() u32 size_z;
};

/* Someone to talk to: with the player near enough, the interact action says its dialog (Explore, dialog/dialog_trigger.h). */
MY_STRUCT()
struct dialog_trigger_component_t
{
	MY_PROPERTY()
	soft_asset_t dialog; // a Dialog (game_assets.h)

	MY_PROPERTY()
	f32 radius; // world units on the ground, from this actor to the player
};
