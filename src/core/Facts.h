#pragma once
// SPDX-License-Identifier: MIT
//
// Character facts as ULANA receives them (characters_update, add_character, player_changed.new), their JSON,
// and the game text helpers they need (UTF-8, names, form ids).

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/Log.h"

namespace core
{
	// A context block ULANA keeps for a character ("ttl": "line" or "conversation").
	struct ContextBlock
	{
		std::string key;
		std::string text;
		std::optional<int> priority;
		std::string ttl;  // "" = not sent
	};

	struct Facts
	{
		std::string name;    // the name the player sees (sanitized); "" = the character cannot take part
		std::string gender;  // male / female / other
		std::string unique_id;
		std::string template_id;
		std::string race;
		std::string voice_hint;  // Skyrim: the voice type's editor id ("FemaleEvenToned")
		bool is_player = false;
		// The mod's own reading (follower, essential, child, hostile, dead): never sent, the protocol has no flags.
		std::vector<std::string> flags;
		double distance_m = -1;  // < 0 = not sent
		std::string trust;       // "" = not sent; else stranger / acquaintance / friend / close_friend / lover / enemy
		std::vector<ContextBlock> context;
	};

	json ToJson(const Facts& a_facts);
	// The blocks as the protocol carries them (a block without a key is dropped; ttl only when valid).
	json ToJson(const std::vector<ContextBlock>& a_blocks);
	// True for the six trust values of the protocol.
	bool ValidTrust(std::string_view a_trust);

	// Game strings as UTF-8: kept as they are when they are valid UTF-8, else read as Windows-1252 (the English
	// game's and many mods' encoding) and converted. Never throws.
	std::string ToUtf8(std::string_view a_text);
	// Removes \ / : * ? " < > | and control characters, trims spaces, caps at 100 characters on a code point
	// boundary. "" when nothing is left.
	std::string SanitizeName(std::string_view a_name);
	// The player's name from the two the game holds: the reference's display name (an override, else the base
	// name) and the base record's name. Character-switching mods (Multiple Characters of Skyrim, PROTEUS) rename
	// only the base, so with a_fromBase the base name wins, and a stale display-name override is ignored; the
	// display name stays the fallback when the base has none. Without a_fromBase: the display name.
	std::string PlayerName(std::string_view a_display, std::string_view a_base, bool a_fromBase);
	// "087750": a form id without its load-order prefix (6 hex digits; light-plugin forms keep their 12-bit id).
	std::string LocalFormId(std::uint32_t a_formId);
}
