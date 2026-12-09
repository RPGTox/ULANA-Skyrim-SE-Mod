#pragma once
// SPDX-License-Identifier: MIT
//
// Skyrim only: the participants stay where they are and look at the player during a conversation (ULANA.esp's
// ULANAHold quest, its aliases Participant0..9, filled through ULANA.HoldParticipants). Followers keep following;
// an actor a quest or scene drives is left alone. The setting hold_participants turns it off.

#include "features/Feature.h"

namespace game
{
	class Hold final : public features::Feature
	{
	public:
		const char* Name() const override { return "Hold"; }
		void OnSessionStart() override;
		void Tick(core::GameClock::time_point a_now) override;

	private:
		std::vector<RE::ActorHandle> _held;  // what ULANAHold holds now (as last sent)
		bool _sync = true;                   // send even when unchanged
		core::GameClock::time_point _next{};
	};
}
