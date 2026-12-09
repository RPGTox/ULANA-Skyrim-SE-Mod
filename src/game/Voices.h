#pragma once
// SPDX-License-Identifier: MIT
//
// The voices in Skyrim: ULANA's clips played as game sounds from the speaker's head (no Say, no .lip), and the
// game's own voices beside them. Main thread.

namespace game::Voices
{
	// Plays a clip from a_actor's head. 0 when it cannot (a_why says why).
	std::uint64_t Play(RE::Actor* a_actor, const std::string& a_clipUtf8, std::string& a_why);
	bool Playing(std::uint64_t a_voice);
	void Release(std::uint64_t a_voice);
	void ReleaseAll();
	// ULANA's pause: every voice playing now (ULANA's and the loaded actors' own) is paused; false resumes them.
	void Hold(bool a_on);

	// a_actor is in the dialogue menu with the player, or says a quest / scene line (for the player: any dialogue
	// menu is open). Its ULANA line gives way.
	bool InGameDialogue(RE::Actor* a_actor);
	// A line of a_topic said by a_actor belongs to the game's dialogue (the player's dialogue menu with it, a
	// quest, a scene, a service), not background chatter or a combat bark.
	bool DialogueLine(RE::Actor* a_actor, RE::TESTopic* a_topic);
	// The participants' background chatter is cut; so are the combat barks and engine subtitles of the characters
	// saying a ULANA line.
	void KeepQuiet(const std::vector<RE::Actor*>& a_participants, const std::vector<RE::Actor*>& a_sayingUlanaLine);

	// Files of earlier versions (dialogue voice files, a work folder) are deleted.
	void CleanOldFiles();
}
