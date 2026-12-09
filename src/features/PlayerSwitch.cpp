// SPDX-License-Identifier: MIT
#include "features/PlayerSwitch.h"

#include "core/Messages.h"
#include "features/CharacterContext.h"

namespace features
{
	void PlayerSwitch::Reset()
	{
		_signature.reset();
		_candidate.reset();
		_candidateTicks = 0;
	}

	void PlayerSwitch::Tick(core::GameClock::time_point a_now)
	{
		if (a_now < _next) return;
		_next = a_now + kTick;
		const bool on = Settings().Bool(core::manifest::id::kMonitorPlayerSwitch);
		Game().SetPlayerNameFromBase(on);
		if (!on) {
			Reset();  // turned on later: the current character is the start, not a switch
			return;
		}
		if (!Game().HostReady()) return;
		const auto host = Game().Host();
		const auto facts = Game().FactsOf(host);
		const std::string sig = Game().PlayerSignature();
		const auto pos = Game().HeadPosition(host).value_or(core::Vec3{});
		if (facts.name.empty() || sig.empty()) return;
		if (!_signature || *_signature == sig) {
			_signature = sig;
			_name = facts.name;
			_candidate.reset();
			_lastPos = pos;
			return;
		}
		// Debounce: a switch changes the name, sex and race over a second or more (kStableTicks).
		if (!_candidate || *_candidate != sig) {
			_candidate = sig;
			_candidateTicks = 0;
			return;
		}
		if (++_candidateTicks < kStableTicks) return;
		if (facts.name == _name) {
			// Same character, its sex or race settled late (or changed by another mod): not a switch. ULANA gets
			// the new facts with the characters.
			core::log::Info("player {}: sex or race changed, not a switch", facts.name);
			_signature = sig;
			_candidate.reset();
			_lastPos = pos;
			if (Link().Connected()) _characters.SendNow();
			return;
		}
		const std::string old = _name;
		const double moved = core::Length(pos - _lastPos);
		const double earshot = Settings().Float(core::manifest::id::kEarshotM);
		const bool isNear = earshot <= 0 || moved <= earshot;
		_signature = sig;
		_name = facts.name;
		_candidate.reset();
		_lastPos = pos;
		core::log::Info("player changed: {} -> {} ({:.1f} m away)", old, facts.name, moved);
		if (_onSwitched) _onSwitched();
		if (Link().Connected()) {
			// ULANA's roles follow the switch, after its switch delay, without character_added /
			// character_removed: so do ours, or the old character's death, hits and fights would not be a
			// participant's.
			Roster().SwitchReported(old, facts, Link().GetState().SwitchDebounceS(), a_now);
			auto now = facts;
			AddContext(Ctx(), now, host);
			Link().Request("player_changed", core::msg::PlayerChanged(old, now, isNear));
			_characters.SendNow();
		}
	}
}
