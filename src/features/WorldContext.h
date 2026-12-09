#pragma once
// SPDX-License-Identifier: MIT
//
// World context (capabilities.context.world): where and when the conversation happens, as three world blocks (a
// context_update without character) that fill the main prompts' variables:
//
//   key        text                        fills                  priority
//   location   "Dragonsreach, Whiterun"    {location}             90
//   time       "21:15" (the game's clock)  {time}, {time_group}   80
//   weather    "It is snowing."            {weather}              60
//
// All with ttl "conversation". The player switches each kind on or off in ULANA's Game Mod tab (welcome /
// settings_changed world_context); a kind switched off is neither gathered nor sent. ULANA clears every block when
// a conversation ends, so they are sent at each conversation start, then again for a kind whose value changed (the
// place, the hour, the weather) or that was switched on; an empty text removes a block (the weather indoors).
// request_context gets them too, with the characters' context (CharacterContext).

#include <optional>
#include <vector>

#include "features/Feature.h"

namespace features
{
	inline constexpr const char* kLocationKey = "location";
	inline constexpr const char* kTimeKey = "time";
	inline constexpr const char* kWeatherKey = "weather";

	class WorldContext final : public Feature
	{
	public:
		const char* Name() const override { return "WorldContext"; }
		core::json Capability() const override;
		void Install(Context& a_ctx) override;
		void OnSessionStart() override { Forget(); }
		void OnDisconnected() override { Forget(); }
		void Tick(core::GameClock::time_point a_now) override;

		// The switched-on blocks now, for request_context's reply (kinds without a value left out), taken as sent.
		std::vector<core::ContextBlock> Current();

		static constexpr auto kCheck = std::chrono::seconds(1);

	private:
		// A kind switched off, or without a value, is empty.
		struct State
		{
			std::string location;
			std::optional<int> hour;  // the whole hour: the time block is sent again when it changes
			std::string time;
			std::string weather;
		};
		State Read();
		void Forget() { _sent.reset(); }

		std::optional<State> _sent;  // what ULANA has for this conversation (none: nothing sent yet)
		std::uint64_t _conversation = 0;
		core::GameClock::time_point _next{};
	};
}
