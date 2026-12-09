#pragma once
// SPDX-License-Identifier: MIT
//
// Skyrim only: ULANA.esp's lines in the game's dialogue menu ("Add to Conversation" / "Remove from Conversation",
// shown while the setting add_dialogues is on). Their conditions read the global ULANAAddDialogues and the faction
// ULANAParticipantFaction, which this module keeps in line with the settings and the participants.

#include "features/Feature.h"

namespace game
{
	class Dialogues final : public features::Feature
	{
	public:
		const char* Name() const override { return "Dialogues"; }
		void Install(features::Context& a_ctx) override;
		void OnSessionStart() override { Apply(); }
		void Tick(core::GameClock::time_point a_now) override;

	private:
		void Apply();

		core::GameClock::time_point _next{};
	};
}
