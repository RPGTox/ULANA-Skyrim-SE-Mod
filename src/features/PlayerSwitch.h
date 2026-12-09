#pragma once
// SPDX-License-Identifier: MIT
//
// player_changed: the player became another character (a character-switching mod: Multiple Characters of Skyrim,
// PROTEUS), reported once the switch is stable for about 3 seconds, with "near" when the new character is within
// earshot of where the old one stood. Off unless the setting monitor_player_switch is on; on, the player's name is
// read from the base record (GameAdapter::SetPlayerNameFromBase). A load is never a switch, and neither is a change
// of sex or race alone (it is adopted silently, the characters sent again).

#include <functional>
#include <optional>

#include "features/Characters.h"

namespace features
{
	class PlayerSwitch final : public Feature
	{
	public:
		PlayerSwitch(Characters& a_characters, std::function<void()> a_onSwitched) :
			_characters(a_characters), _onSwitched(std::move(a_onSwitched)) {}

		const char* Name() const override { return "PlayerSwitch"; }
		core::json Capability() const override { return { { "player_changed", true } }; }
		void OnSessionStart() override { Reset(); }
		void Tick(core::GameClock::time_point a_now) override;

		static constexpr auto kTick = std::chrono::milliseconds(500);
		// Ticks a new signature must stay the same before it counts: the switching mods apply the name, then the sex,
		// then the race, from Papyrus, over a second or more under script load; 5 more ticks = 3 s of the same
		// signature, so one switch is reported once, with its final race and sex.
		static constexpr int kStableTicks = 5;

	private:
		void Reset();

		Characters& _characters;
		std::function<void()> _onSwitched;
		std::optional<std::string> _signature;
		std::string _name;
		std::optional<std::string> _candidate;
		int _candidateTicks = 0;
		core::Vec3 _lastPos;
		core::GameClock::time_point _next{};
	};
}
