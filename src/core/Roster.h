#pragma once
// SPDX-License-Identifier: MIT
//
// The running conversation's participants, as ULANA reports them (conversation_started, character_added,
// character_removed, conversation_ended). Membership checks accept a unique id or a name.

#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/Facts.h"

namespace core
{
	class Roster
	{
	public:
		void Started(const json& a_participants);
		void Ended();
		void Added(const std::string& a_who);
		void Removed(const std::string& a_who);
		// A player switch (player_changed): ULANA swaps the roles itself, without character_added /
		// character_removed. The old player character stays as an NPC participant (by name, the address
		// player_changed.old gave); the new one, if a participant, is the player now. A far switch ends the
		// conversation (conversation_ended follows).
		void PlayerSwitched(const std::string& a_old, const Facts& a_new);
		// A switch reported to ULANA (player_changed), a_delayS its switch delay (switch_debounce_s). ULANA applies
		// a switch once it has stayed the same for the delay: of several within it only the last applies, from the
		// player character before the first, and none when the player is back on that one. The list follows the
		// same way: PlayerSwitched in Tick once the delay has passed, at once with a delay of 0. Outside a
		// conversation nothing; a conversation starting or ending drops a pending switch (as ULANA does).
		using SteadyTime = std::chrono::steady_clock::time_point;
		void SwitchReported(const std::string& a_old, const Facts& a_new, double a_delayS, SteadyTime a_now);
		void Tick(SteadyTime a_now);
		bool SwitchPending() const { return _pending.has_value(); }

		bool Running() const { return _running; }
		// Counts the conversations: changes when one starts or ends (also when a new one starts before the end of
		// the last was seen), so a feature can tell a new conversation from the same one.
		std::uint64_t Conversation() const { return _conversation; }
		bool Contains(const std::string& a_who) const { return _who.contains(a_who); }
		// True when the character (by unique id or by name) is a participant.
		bool Contains(const Facts& a_facts) const;
		// The participant addresses that name this character (its name first: names are unique in a
		// conversation, and ULANA accepts both).
		std::vector<std::string> AddressesOf(const Facts& a_facts) const;
		const std::set<std::string>& All() const { return _who; }

		// The name the player sees for an address, remembered when the mod added or met the character, so a
		// reason can name a participant who is no longer loaded. a_who when unknown.
		void RememberName(const std::string& a_who, const std::string& a_name);
		std::string NameOf(const std::string& a_who) const;

	private:
		bool _running = false;
		std::uint64_t _conversation = 0;
		std::set<std::string> _who;
		std::map<std::string, std::string> _names;
		struct PendingSwitch
		{
			std::string from;  // the player character before the first switch of the run
			Facts to;          // the latest
			SteadyTime due;
		};
		std::optional<PendingSwitch> _pending;
	};
}
