// SPDX-License-Identifier: MIT
#include "core/Manifest.h"

namespace core::manifest
{
	std::string_view TypeName(Type a_type)
	{
		switch (a_type) {
		case Type::kBool: return "bool";
		case Type::kInt: return "int";
		case Type::kFloat: return "float";
		case Type::kChoice: return "choice";
		case Type::kText: return "text";
		case Type::kKey: return "key";
		}
		return "text";
	}

	const std::vector<Setting>& Settings()
	{
		static const std::vector<Setting> list{
			{ id::kAddKey, Type::kKey, "Add to Conversation",
				"Start a conversation with the target, or bring them into the current one.", "" },
			{ id::kRemoveKey, Type::kKey, "Remove from Conversation",
				"Remove the target from the current conversation. If the target is the last participant, ends the conversation.",
				"" },
			{ id::kEndKey, Type::kKey, "End Conversation", "End the conversation.", "" },
			{ id::kAddCompanionsKey, Type::kKey, "Add Followers to Conversation",
				"Start a conversation with every follower close by, or bring them into the current one.", "" },
			{ id::kTargetMode, Type::kChoice, "Target",
				"dialogue_first: the NPC in vanilla dialogue when there is one, else the one under the crosshair. "
				"crosshair_only: always the NPC under the crosshair.",
				kTargetDialogueFirst, std::nullopt, std::nullopt, std::nullopt, { kTargetDialogueFirst, kTargetCrosshairOnly } },
			{ id::kAddCompanionsRadiusM, Type::kFloat, "Add Followers radius (m)",
				"Followers farther than this are not added by Add Followers to Conversation.", 50.0, 5.0, 200.0, 5.0 },
			{ id::kAutoStartCompanions, Type::kBool, "Automatically start a conversation with Followers on load",
				"After a save is loaded, a conversation starts by itself with every follower within the Add Followers "
				"radius (once per load, when ULANA is running).",
				false },
			{ id::kEarshotM, Type::kFloat, "Earshot (m)",
				"A participant farther than this from the player leaves the conversation (out of earshot). 0 turns "
				"this off.",
				100.0, 0.0, 200.0, 5.0 },
			{ id::kAddDialogues, Type::kBool, "Add ULANA dialogues",
				"Adds two lines to the vanilla dialogue of every character you can talk to: \"Let's talk. (Add to ULANA "
				"conversation)\" and \"That will be all. (Remove from ULANA conversation)\". Creatures only have dialogue "
				"when their race allows it.",
				true },
			{ id::kGiveSpells, Type::kBool, "Give ULANA spells",
				"Give the player the four ULANA commands as spells (Add to conversation, Remove from conversation, End "
				"conversation, Add Followers to Conversation).",
				false },
			{ id::kGivePowers, Type::kBool, "Give ULANA lesser powers",
				"Give the player the four ULANA commands as lesser powers (Add to conversation, Remove from "
				"conversation, End conversation, Add Followers to Conversation).",
				true },
			{ id::kPositionsHz, Type::kInt, "Position updates per second",
				"How often the speakers' positions go to ULANA during a conversation (spatial sound).", 8, 5.0, 10.0, 1.0 },
			{ id::kMonitorPlayerSwitch, Type::kBool,
				"Monitor character switching (Multiple Characters of Skyrim/PROTEUS compatibility)",
				"Tell ULANA when you switch to another character with Multiple Characters of Skyrim or PROTEUS, so the "
				"conversation follows the character you now play; the new character also gets the ULANA spells / lesser "
				"powers that are on. Off: the player is never reported as switched.",
				false },
			{ id::kHoldParticipants, Type::kBool, "Keep participants in place",
				"While a conversation runs, its characters stay where they are and look at you instead of walking away. "
				"Followers keep following you closely (a follower you told to wait stays waiting). Characters a quest "
				"needs (in a scene, or driven by a quest) are always left free.",
				true },
			{ id::kLipsyncMethod, Type::kChoice, "Lip sync",
				"phonemes: the mouth follows the words, from ULANA's phoneme timings of each line (NPCs and your own "
				"voiced lines). A line without timings (a language without aligner data) uses the envelope. envelope: the "
				"mouth only follows the loudness of the voice.",
				kLipsyncPhonemes, std::nullopt, std::nullopt, std::nullopt, { kLipsyncPhonemes, kLipsyncEnvelope } },
			{ id::kVanillaDialogueBlacklist, Type::kText, "Vanilla dialogue blacklist",
				"Lines of the game's own dialogues that are never sent to ULANA (game event vanilla_dialogue): texts "
				"separated by semicolons (;). A line containing one of them is left out (case ignored). Empty: every "
				"line is sent.",
				"" },
			{ id::kDebugLog, Type::kBool, "Debug log",
				"Write more detail to the plugin's log (Documents/My Games/Skyrim Special Edition/SKSE/ULANA.log).",
				false },
		};
		return list;
	}

	const Setting* FindSetting(std::string_view a_id)
	{
		for (const auto& s : Settings()) {
			if (a_id == s.id) return &s;
		}
		return nullptr;
	}

	json ModSettingsJson()
	{
		json out = json::array();
		for (const auto& s : Settings()) {
			json o = json::object();
			o["id"] = s.id;
			o["type"] = TypeName(s.type);
			o["label"] = s.label;
			o["description"] = s.description;
			o["default"] = s.default_value;
			if (s.min) o["min"] = s.type == Type::kInt ? json(static_cast<int>(*s.min)) : json(*s.min);
			if (s.max) o["max"] = s.type == Type::kInt ? json(static_cast<int>(*s.max)) : json(*s.max);
			if (s.step) o["step"] = s.type == Type::kInt ? json(static_cast<int>(*s.step)) : json(*s.step);
			if (!s.options.empty()) o["options"] = s.options;
			out.push_back(std::move(o));
		}
		return out;
	}

	const std::vector<EventKind>& EventKinds()
	{
		static const std::vector<EventKind> list{
			{ kind::kParticipantDeath, true, "A participant dies and leaves the conversation, with the killer's name." },
			{ kind::kParticipantDowned, true,
				"A participant is knocked unconscious (bleeding out), with the attacker's name when known. They stay in "
				"the conversation." },
			{ kind::kParticipantKill, false,
				"Your character or a participant kills someone who is not a participant (a participant's death is told by "
				"participant_death)." },
			{ kind::kParticipantHit, false,
				"Your character or a participant is hit, with who struck, and with which spell (a weapon is not named; at "
				"most once every 5 seconds per pair)." },
			{ kind::kCombat, true, "A participant starts or stops fighting." },
			{ kind::kItem, false, "Your character gives an item to a participant, or a participant gives one to your character." },
			{ kind::kSpell, false, "Your character or a participant casts a spell (not the ULANA powers)." },
			{ kind::kLocation, false, "Your character arrives in a new place (a city, a dungeon, a building)." },
			{ kind::kVanillaDialogue, false,
				"Experimental: lines a participant says in the game's own dialogues (the dialogue menu, quests, scenes), "
				"and your character's choices in the dialogue menu, are added to the conversation." },
		};
		return list;
	}

	const std::vector<std::string>& Actions()
	{
		static const std::vector<std::string> list{ "follow", "inventory", "offended", "forgiven" };
		return list;
	}
}
