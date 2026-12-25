/* date = December 20th 2026 */

/* The game's own components: data in an actor, saved in the level and edited in the editor like the engine's ones. Each struct says it
 * is one (MY_STRUCT(Component=Health)): its number (GameType_Health), its game_component_Health_t and its row in k_game_types are
 * generated (game/generated/game_types_generated.h). The engine knows them by what GameModuleData says, never by their structs. Only
 * data: no game code runs for them in the editor. For code of its own while the game runs, Callbacks=(Begin, Update, End): engine_context.h.
 * A list is a fixed array (Unit's cards). All the words a mark can have: reflection_includes.h.
 */

/** The first component of that game type of an actor, with its type (game_component_Health_t*...); 0 if it has none. */
#define GAME_ACTOR_FIND_COMPONENT(actor, name) ((game_component_##name##_t*)ActorFindComponent((actor), GameType_##name))

/* How much a character can take. What it has left during a fight is the game's, not the component's (the level keeps the
 * starting value). */
MY_STRUCT(Component=Health)
struct health_component_t
{
	MY_PROPERTY()
	s32 max_health;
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
	Card_Hook,      // a hit from far that pulls
	Card_Nova,      // every enemy around the one who plays it
	Card_FieldKit,  // heals a cross of tiles
	Card_Emp,       // the enemy loses its next turn
	Card_Overclock, // hits harder this turn
	Card_Echo,      // the last card played this turn, again and for free. There is only one

	Card_Num
};

/* A character that fights in a battle: whose side, how far it walks in a turn, its basic attack, and the cards it brings (heroes). */
MY_STRUCT(Component=Unit)
struct unit_component_t
{
	MY_PROPERTY()
	enum_unit_team team;

	MY_PROPERTY()
	u32 move_range;   // tiles it may walk in a turn

	MY_PROPERTY()
	u32 attack_range; // tiles (counted along the grid) its basic attack reaches

	MY_PROPERTY()
	s32 attack_damage;

	MY_PROPERTY(ConfigSize)
	enum_card cards[UNIT_CARDS_MAX]; // its cards in the shared deck (data/game_sizes.config; Card_None: none). Enemies have none; if no
	                                 // hero has any, the battle is fought with the player's own deck (deck/deck.h)

	MY_PROPERTY()
	u32 attack_push;  // tiles its basic attack pushes the one it hits

	MY_PROPERTY()
	f32 bar_height;   // world units from its feet to its health bar; 0 = the usual (a character's height)
};

/* Someone who calls others to the fight: every so many of its turns, one more next to it, while there are less than max besides it. */
MY_STRUCT(Component=Summon)
struct summon_component_t
{
	MY_PROPERTY()
	soft_asset_t actor; // an Actor with Unit and Health

	MY_PROPERTY()
	u32 every_turns;

	MY_PROPERTY()
	u32 max;
};

/* The facts of the story: what the game remembers from one level to another (a bit each, story/progress.h). */
MY_ENUM()
enum enum_story : u32
{
	Story_None,
	Story_MetJax,
	Story_MothDefeated,      // the boss of The Drain
	Story_MetSable,          // the card shop
	Story_ArchivistDefeated, // the boss of The Archive: the end

	Story_Num
};
static_assert(Story_Num <= 32, "The facts are the bits of a u32");

/* An actor that is only in the level before something happens, or only after it. Looked at when the level is loaded. */
MY_STRUCT(Component=StoryGate, Callbacks=(Begin))
struct story_gate_component_t
{
	MY_PROPERTY()
	enum_story story;

	MY_PROPERTY()
	bool b_after; // there once it has happened; false: there until then
};

/* What winning the battle of this level gives (in any actor of it), and the level that comes after it, won or lost. */
MY_STRUCT(Component=BattleReward)
struct battle_reward_component_t
{
	MY_PROPERTY()
	enum_story story;    // it has happened

	MY_PROPERTY()
	u32 credits;

	MY_PROPERTY()
	enum_card card;

	MY_PROPERTY()
	soft_asset_t dialog; // a Dialog, said there

	MY_PROPERTY()
	name_t level;        // its name ("the_drain")
};

/* The floor of a level: where its battle is fought and, exploring, where one walks (a level without it has no walls). Its tile (0, 0) is where this actor is (on whole world units: a tile is 1 x 1, the editor's grid), and it
 * goes width tiles along x and depth along z. */
MY_STRUCT(Component=BattleGrid)
struct battle_grid_component_t
{
	MY_PROPERTY()
	u32 width;
	MY_PROPERTY()
	u32 depth;
};

#define INTERACT_RADIUS_DEFAULT 1.8f // how far the interact action reaches, if the component does not say (its radius is 0)

/* A way to another level: the interact action near it goes there, to the door with that id. Its actor is on the floor, where whoever
 * comes in by it appears. */
MY_STRUCT(Component=Door)
struct door_component_t
{
	MY_PROPERTY()
	name_t level;               // the other level, by its name

	MY_PROPERTY()
	name_t label;               // what the player reads next to it

	MY_PROPERTY()
	u32 id;                     // from 1, in this level

	MY_PROPERTY()
	u32 target_door;            // the id of the one it goes to, in the other level

	MY_PROPERTY()
	f32 radius;                 // world units on the ground, from this actor to the player; 0 = INTERACT_RADIUS_DEFAULT

	MY_PROPERTY()
	enum_story needs;           // closed until it has happened

	MY_PROPERTY()
	soft_asset_t locked_dialog; // a Dialog, said while it is closed
};

/* Something the interact action uses: what it does is said by the actor's blueprint, which hears OnInteract. */
MY_STRUCT(Component=Interactable)
struct interactable_component_t
{
	MY_PROPERTY()
	name_t label; // what the player reads next to it ("Old terminal"); none = the actor's name

	MY_PROPERTY()
	f32 radius;   // world units on the ground, from this actor to the player; 0 = INTERACT_RADIUS_DEFAULT
};

/* What nobody walks through nor stands on: size_x x size_z tiles around where its actor is (a crate). */
MY_STRUCT(Component=Obstacle)
struct obstacle_component_t
{
	MY_PROPERTY()
	u32 size_x;
	MY_PROPERTY()
	u32 size_z;
};

/* What happens when a dialog has been said to the end. */
MY_ENUM()
enum enum_dialog_outcome : u32
{
	DialogOutcome_None,
	DialogOutcome_Battle, // the battle of this level begins
	DialogOutcome_Shop,   // the card shop opens

	DialogOutcome_Num
};

/* Someone to talk to: with the player near enough, the interact action says its dialog (Explore, explore/explore_near.h). */
MY_STRUCT(Component=DialogTrigger)
struct dialog_trigger_component_t
{
	MY_PROPERTY()
	soft_asset_t dialog; // a Dialog (game_assets.h)

	MY_PROPERTY()
	f32 radius; // world units on the ground, from this actor to the player; 0 = INTERACT_RADIUS_DEFAULT

	MY_PROPERTY()
	enum_story after;             // once this has happened...

	MY_PROPERTY()
	soft_asset_t dialog_after;    // ... it says this one (none: the same as before)

	MY_PROPERTY()
	enum_story sets;              // what has happened when it has been said

	MY_PROPERTY()
	enum_dialog_outcome outcome;
};
