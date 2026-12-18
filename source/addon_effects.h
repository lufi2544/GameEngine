/* date = December 18th 2026 */
#pragma once

/* What can be painted on the level. Apart from addon.h because the game asks by effect (engine_api_t::AddonAt). */

// The names go in the level files; the numbers, in data/addons.hlsli.
MY_ENUM()
enum enum_addon_effect : u32
{
	AddonEffect_Water,
	AddonEffect_Blood,

	AddonEffect_Num
};
