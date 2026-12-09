#pragma once
// SPDX-License-Identifier: MIT
//
// ULANA's state for this game, merged from welcome (the whole state) and settings_changed (the fields it
// carries). Features read it through these accessors only.

#include <map>
#include <optional>
#include <set>
#include <string>

#include "core/Log.h"

namespace link
{
	struct NearbyNpcs
	{
		int npcs = 6;
		double interval_s = 30.0;
		double radius_m = 20.0;
	};

	class State
	{
	public:
		// A welcome: the state starts over from it.
		void Welcome(const core::json& a_data);
		// A settings_changed: only the fields it carries change.
		void Changed(const core::json& a_data);

		// True when ULANA reports this event kind (a kind missing from tracked_events is off).
		bool Tracked(const std::string& a_kind) const;
		bool ActionEnabled(const std::string& a_id) const { return _actions.contains(a_id); }
		bool ExternalEvents() const { return _externalEvents; }
		// game_only (default) / overlay_only / both.
		const std::string& GameSubtitles() const { return _gameSubtitles; }
		const std::optional<NearbyNpcs>& Nearby() const { return _nearby; }
		const core::json& ModSettings() const { return _modSettings; }
		// Whether ULANA wants the declared character context kind a_key for the player character (a_forPlayer)
		// or for NPCs: false only when character_context switches it off; true before any character_context and
		// for a key it does not list (ulana_context_enabled's rule). Never gather or send a block that is off.
		bool ContextEnabled(const std::string& a_key, bool a_forPlayer) const;
		// Whether ULANA wants the declared world context kind a_key (location, time, weather): false only when
		// world_context switches it off; true before any world_context and for a key it does not list
		// (ulana_world_context_enabled's rule). Never gather or send a kind that is off.
		bool WorldContextEnabled(const std::string& a_key) const;
		// ULANA's switch delay in seconds: a player-character switch applies once it has stayed the same this long
		// (0 = at once). ULANA's default (1 s) until a welcome or settings_changed carries it.
		double SwitchDebounceS() const { return _switchDebounceS; }
		const std::string& UlanaVersion() const { return _ulanaVersion; }
		bool Welcomed() const { return _welcomed; }

	private:
		void Merge(const core::json& a_data);

		bool _welcomed = false;
		std::string _ulanaVersion;
		std::map<std::string, bool> _tracked;
		std::set<std::string> _actions;
		bool _externalEvents = true;
		std::string _gameSubtitles = "game_only";
		std::optional<NearbyNpcs> _nearby;
		core::json _modSettings = core::json::object();
		std::map<std::string, bool> _contextPlayer;  // character_context.player
		std::map<std::string, bool> _contextNpcs;    // character_context.npcs
		std::map<std::string, bool> _worldContext;   // world_context
		double _switchDebounceS = 1.0;
	};
}
