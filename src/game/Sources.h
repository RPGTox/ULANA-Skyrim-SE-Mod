#pragma once
// SPDX-License-Identifier: MIT
//
// The game's event sources -> GameAdapter's plain events, handled on the main thread: world events (deaths,
// knockouts, hits, combat, items, spells, locations, fast travel), the game's own dialogue lines (topic info
// events) and other mods' events (SKSE mod events).

#include "game/GameAdapter.h"

namespace game::Sources
{
	void Install(std::function<void(const WorldEvent&)> a_world, std::function<void(const VanillaLine&)> a_lines,
		std::function<void(const ModEvent&)> a_mods);
	// Per frame: lines whose text was not readable yet are retried for about half a second.
	void Tick();
	// The name the player sees ("Someone" for an unnamed actor). The player's follows PlayerNameFromBase.
	std::string NameOf(RE::TESObjectREFR* a_ref);
	// The player's name read from the base record (core::PlayerName); set from the setting monitor_player_switch.
	void SetPlayerNameFromBase(bool a_on);
	bool PlayerNameFromBase();
}
