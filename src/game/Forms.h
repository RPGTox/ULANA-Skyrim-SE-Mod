#pragma once
// SPDX-License-Identifier: MIT
//
// ULANA.esp's forms (an ESL: local ids 0x800..0xFFF).

namespace game::Forms
{
	constexpr const char* kPluginName = "ULANA.esp";

	constexpr std::uint32_t kPowers[] = { 0x810, 0x811, 0x812, 0x813 };  // Add, Remove, End, Add Followers
	constexpr std::uint32_t kSpells[] = { 0x820, 0x821, 0x822, 0x823 };
	constexpr std::uint32_t kVoiceSound = 0x870;  // ULANAVoice
	constexpr std::uint32_t kHoldQuest = 0x880;   // ULANAHold
	constexpr std::uint32_t kAddDialoguesGlobal = 0x890;
	constexpr std::uint32_t kParticipantFaction = 0x891;

	template <class T>
	T* Get(std::uint32_t a_localId)
	{
		auto data = RE::TESDataHandler::GetSingleton();
		return data ? data->LookupForm<T>(a_localId, kPluginName) : nullptr;
	}
}
