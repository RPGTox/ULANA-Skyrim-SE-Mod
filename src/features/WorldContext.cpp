// SPDX-License-Identifier: MIT
#include "features/WorldContext.h"

#include <cmath>

#include "core/Messages.h"

namespace features
{
	using core::json;

	namespace
	{
		constexpr const char* kTtl = "conversation";
		constexpr int kLocationPriority = 90;
		constexpr int kTimePriority = 80;
		constexpr int kWeatherPriority = 60;

		core::ContextBlock Block(const char* a_key, const std::string& a_text, int a_priority)
		{
			return { a_key, a_text, a_priority, kTtl };
		}
	}

	json WorldContext::Capability() const
	{
		json keys = json::array();
		keys.push_back({ { "key", kLocationKey },
			{ "description", "Where you are: the building or cave, then the city or hold (\"Dragonsreach, Whiterun\")." } });
		keys.push_back({ { "key", kTimeKey }, { "description", "The hour of the game's clock (\"21:15\")." } });
		keys.push_back({ { "key", kWeatherKey }, { "description", "The weather outdoors (\"It is snowing.\"); none indoors." } });
		return { { "context", { { "world", std::move(keys) } } } };
	}

	void WorldContext::Install(Context& a_ctx)
	{
		Feature::Install(a_ctx);
		// A switch the player changed applies at once: the next tick compares, without waiting for kCheck.
		Link().OnStateChanged([this] { _next = {}; });
	}

	WorldContext::State WorldContext::Read()
	{
		const auto& state = Link().GetState();
		const bool location = state.WorldContextEnabled(kLocationKey);
		const bool time = state.WorldContextEnabled(kTimeKey);
		const bool weather = state.WorldContextEnabled(kWeatherKey);
		State st;
		if (!location && !time && !weather) return st;
		const auto s = Game().PlayerSurroundings();
		if (location) st.location = s.place;
		if (time && s.hour) {
			st.time = core::texts::GameHour(*s.hour);
			if (!st.time.empty()) st.hour = static_cast<int>(std::floor(*s.hour)) % 24;
		}
		if (weather) st.weather = core::texts::Weather(s.sky);
		return st;
	}

	std::vector<core::ContextBlock> WorldContext::Current()
	{
		std::vector<core::ContextBlock> out;
		if (!Game().HostReady()) return out;
		const State now = Read();
		if (!now.location.empty()) out.push_back(Block(kLocationKey, now.location, kLocationPriority));
		if (!now.time.empty()) out.push_back(Block(kTimeKey, now.time, kTimePriority));
		if (!now.weather.empty()) out.push_back(Block(kWeatherKey, now.weather, kWeatherPriority));
		if (Roster().Running()) {
			_sent = now;
			_conversation = Roster().Conversation();
		}
		return out;
	}

	void WorldContext::Tick(core::GameClock::time_point a_now)
	{
		if (!Link().Connected() || !Roster().Running()) {
			Forget();
			return;
		}
		// A new conversation: ULANA cleared the last one's blocks.
		const bool fresh = !_sent || _conversation != Roster().Conversation();
		if (!fresh && a_now < _next) return;
		_next = a_now + kCheck;
		if (!Game().HostReady()) return;
		const auto& state = Link().GetState();
		const State now = Read();
		const State before = fresh ? State{} : *_sent;
		std::vector<core::ContextBlock> changed;
		// A kind switched off is not sent at all (not even emptied: ULANA leaves it out itself). An empty text
		// removes the block: only when one was sent.
		if (state.WorldContextEnabled(kLocationKey) && now.location != before.location)
			changed.push_back(Block(kLocationKey, now.location, kLocationPriority));
		if (state.WorldContextEnabled(kTimeKey) && now.hour != before.hour)
			changed.push_back(Block(kTimeKey, now.time, kTimePriority));
		if (state.WorldContextEnabled(kWeatherKey) && now.weather != before.weather)
			changed.push_back(Block(kWeatherKey, now.weather, kWeatherPriority));
		_sent = now;
		_conversation = Roster().Conversation();
		if (changed.empty()) return;
		Link().Fact("context_update", core::msg::ContextUpdate("", changed));
	}
}
