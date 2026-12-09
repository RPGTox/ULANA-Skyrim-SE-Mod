#pragma once
// SPDX-License-Identifier: MIT
//
// characters_update: who is there (the player first, then the followers and the participants), at session
// start, after each welcome, and when it changes (checked every 2 seconds, distances aside).

#include "features/Feature.h"

namespace features
{
	class Characters final : public Feature
	{
	public:
		const char* Name() const override { return "Characters"; }
		core::json Capability() const override { return { { "voice_hint", true } }; }
		void OnSessionStart() override;
		void OnConnected() override;
		void Tick(core::GameClock::time_point a_now) override;

		// Sends characters_update now. False when the player is not ready (nothing sent).
		bool SendNow();

	private:
		std::vector<core::Facts> Collect();

		std::string _last;  // the last list sent, distances aside
		core::GameClock::time_point _next{};
	};
}
