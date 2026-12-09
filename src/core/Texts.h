#pragma once
// SPDX-License-Identifier: MIT
//
// Every text the mod writes for people: the player-facing texts for what ULANA cannot report itself (ULANA
// owns the outcome of every request it answers, through its notifications), the texts for protocol result
// codes, and the roleplay sentences the characters receive (reasons, event texts). Roleplay texts are full
// sentences ending with a period, never technical.

#include <string>
#include <string_view>
#include <vector>

namespace core::texts
{
	// The game's word for the player's companions, as the player sees it in game texts: Skyrim says "follower",
	// never "companion" (the Companions are a guild there).
	struct Terms
	{
		std::string companion = "follower";
		std::string companions = "followers";
	};

	// ---- local, player-facing (no request was sent, so ULANA has nothing to report) ----
	std::string NotRunning();                           // a command while ULANA is not connected
	std::string NobodyTargeted();                       // Add with no target
	std::string CannotTalk(std::string_view a_name);    // Add on a character that cannot take part ("" = unnamed)
	std::string NoCompanionNearby(const Terms& a_terms);
	std::string CompanionsAlreadyIn(const Terms& a_terms);
	std::string ExclusiveFullscreen();                  // the overlay cannot show

	// ---- protocol result codes -> player-facing text ("" for done) ----
	std::string ResultText(std::string_view a_code, std::string_view a_who);

	// ---- roleplay (reasons, game_event texts, action_result reasons) ----
	std::string Killed(std::string_view a_name, std::string_view a_killer);       // "<Name> was killed by <Killer>."
	std::string Died(std::string_view a_name);                                    // "<Name> died."
	std::string KnockedOut(std::string_view a_name, std::string_view a_attacker); // "" attacker: no "by"
	std::string OutOfEarshot(std::string_view a_name);
	std::string HasLeft(std::string_view a_name);
	std::string CannotDoThatNow(std::string_view a_name);                         // an action that failed

	// ---- character context ----
	// What a character wears and has in hand: "Lydia wears Steel Armor, Steel Boots and Steel Helmet. In hand:
	// Steel Sword (right), Flames (left)." a_worn in the game's order; a_right / a_left "" = empty hand (the same
	// name in both: one two-handed item, said once). At most 10 worn items are named.
	std::string Equipment(std::string_view a_name, const std::vector<std::string>& a_worn, std::string_view a_right,
		std::string_view a_left);

	// ---- world context (the time and weather blocks) ----
	// The in-game hour as ULANA reads it, 0-23 with minutes: 21.25 -> "21:15", 7.0 -> "7:00" ("" when not 0 to 24).
	std::string GameHour(double a_hour);
	enum class Sky
	{
		kUnknown,  // no sky (an interior), or a weather without a kind
		kClear,
		kCloudy,
		kRain,
		kSnow,
	};
	// One sentence: "The sky is clear.", "The sky is cloudy.", "It is raining.", "It is snowing." ("" = unknown).
	std::string Weather(Sky a_sky);
}
