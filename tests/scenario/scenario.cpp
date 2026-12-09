// SPDX-License-Identifier: MIT
//
// Scenario test: the real link and features (features::Runtime) with a stub game, against ULANA or the fake ULANA,
// which checks every message against the protocol's schemas:
//   fake_game.exe --as-ulana --seconds 70      (another terminal), then  scenario_tests.exe
//   tools\build.ps1 -Scenario                  runs both
// With ULANA itself holding the ports: fake_game.exe --as-ulana --file <folder>, then scenario_tests.exe --file <folder>.
//
// The stub world: the player Dovahkiin, Lydia (target, follower) and Faendal (follower). The scenario plays a load,
// the player's commands, a pause, a menu, a save, game-driven removals, another mod's event, character switches
// (monitor_player_switch: the base renamed under a stale display name, a late race, a race alone, a load, the
// setting off) and the main menu;
// then sends every remaining message type the mod can send, so the fake ULANA checks them all. Exit code 0 when
// every expected message went out.

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <thread>

#include "core/Messages.h"
#include "features/AutoStart.h"
#include "features/PlayerSwitch.h"
#include "features/Runtime.h"

using core::json;
using namespace std::chrono_literals;

namespace
{
	constexpr game::ActorId kPlayer = 0x14;
	constexpr game::ActorId kLydia = 0xA2C94;
	constexpr game::ActorId kFaendal = 0x1A6D7;

	struct StubActor
	{
		core::Facts facts;
		core::Vec3 head;
		bool dead = false;
		bool loaded = true;
	};

	class StubGame final : public game::GameAdapter
	{
	public:
		StubGame()
		{
			auto make = [](const char* name, const char* gender, const char* id, bool player, core::Vec3 head) {
				StubActor a;
				a.facts.name = name;
				a.facts.gender = gender;
				a.facts.unique_id = id;
				a.facts.race = "Nord";
				a.facts.voice_hint = player ? "" : "FemaleEvenToned";
				a.facts.is_player = player;
				a.head = head;
				return a;
			};
			actors[kPlayer] = make("Dovahkiin", "male", "", true, { 0, 0, 1.7 });
			actors[kLydia] = make("Lydia", "female", "000A2C94", false, { 2, 3, 1.6 });
			actors[kFaendal] = make("Faendal", "male", "0001A6D7", false, { -4, 1, 1.7 });
			actors[kLydia].facts.flags = { "follower" };
			actors[kFaendal].facts.flags = { "follower" };
		}

		std::map<game::ActorId, StubActor> actors;  // the player's facts.name is its base record's name
		// The player reference's display-name override ("" = none): a character-switching mod renames only the base.
		std::string playerOverride;
		bool nameFromBase = false;  // GameAdapter::SetPlayerNameFromBase
		game::ActorId target = kLydia;
		std::string blocker;
		bool paused = false;
		bool frozen = false;
		bool quitting = false;
		std::vector<std::string> notes;
		std::function<void(game::Command, game::ActorId)> command;
		std::vector<std::function<void(const game::WorldEvent&)>> world;
		std::vector<std::function<void(const game::VanillaLine&)>> lines;
		std::vector<std::function<void(const game::ModEvent&)>> mods;
		std::vector<std::function<void(const core::KeyChord&)>> keys;
		std::map<game::VoiceId, int> voices;  // frames left playing
		game::VoiceId nextVoice = 1;

		game::ActorId Host() override { return kPlayer; }
		bool HostReady() override { return true; }
		std::vector<game::ActorId> Followers() override { return { kLydia, kFaendal }; }
		std::vector<game::ActorId> LoadedActors() override { return { kLydia, kFaendal }; }
		core::Facts FactsOf(game::ActorId a) override
		{
			auto it = actors.find(a);
			if (it == actors.end()) return {};
			auto f = it->second.facts;
			if (f.is_player) f.name = PlayerName();
			else f.distance_m = DistanceM(kPlayer, a);
			return f;
		}
		// As SkyrimAdapter: the display name (the override, else the base name), or the base name when switching.
		std::string PlayerName()
		{
			const std::string& base = actors[kPlayer].facts.name;
			return core::PlayerName(playerOverride.empty() ? base : playerOverride, base, nameFromBase);
		}
		game::Equipment EquipmentOf(game::ActorId a) override
		{
			if (a == kLydia) return { { "Steel Armor", "Steel Helmet", "Steel Shield" }, "Steel Sword", "" };
			if (a == kPlayer) return { { "Hide Armor" }, "Iron Sword", "Flames" };
			return {};
		}
		game::ActorId Find(const std::string& who) override
		{
			for (const auto& [id, a] : actors) {
				const std::string name = id == kPlayer ? PlayerName() : a.facts.name;
				if (name == who || (!a.facts.unique_id.empty() && a.facts.unique_id == who)) return id;
			}
			return game::kNoActor;
		}
		std::string NameOf(game::ActorId a) override
		{
			if (a == kPlayer) return PlayerName();
			return actors.contains(a) ? actors[a].facts.name : "Someone";
		}
		bool IsDead(game::ActorId a) override { return !actors.contains(a) || actors[a].dead; }
		bool IsDowned(game::ActorId) override { return false; }
		bool IsLoaded(game::ActorId a) override { return actors.contains(a) && actors[a].loaded; }
		bool CanTalk(game::ActorId a) override { return actors.contains(a) && !actors[a].dead; }
		double DistanceM(game::ActorId x, game::ActorId y) override
		{
			if (!actors.contains(x) || !actors.contains(y)) return -1;
			return core::Length(actors[x].head - actors[y].head);
		}
		std::optional<core::Vec3> HeadPosition(game::ActorId a) override
		{
			if (!actors.contains(a)) return std::nullopt;
			return actors[a].head;
		}
		double Facing(game::ActorId) override { return 0.3; }
		std::optional<double> CameraHeading() override { return 0.5; }
		std::string PlayerSignature() override
		{
			const auto& f = actors[kPlayer].facts;
			return PlayerName() + "|" + f.gender + "|" + f.race;
		}
		void SetPlayerNameFromBase(bool a_on) override { nameFromBase = a_on; }
		void ForgetActors() override {}
		game::Surroundings surroundings{ "Dragonsreach, Whiterun", 21.25, core::texts::Sky::kSnow };
		game::Surroundings PlayerSurroundings() override { return surroundings; }

		game::ActorId Target(bool) override { return target; }
		std::string InputBlocker() override { return blocker; }
		bool HotkeysAllowed() override { return blocker.empty(); }
		bool IsPaused() override { return paused; }
		bool IsQuitting() override { return quitting; }
		void Notify(const std::string& t) override
		{
			notes.push_back(t);
			std::printf("   in game: %s\n", t.c_str());
		}
		void ShowMessageBox(const std::string& t) override { Notify(t); }
		bool GiveEntryPoints(bool, bool) override { return true; }
		void BlockKeys(bool on, const std::set<std::uint32_t>&) override { blocked = on; }
		bool KeysBlocked() override { return blocked; }
		void Freeze(bool on) override { frozen = on; }
		bool ExclusiveFullscreen() override { return false; }

		void SubscribeKeys(std::function<void(const core::KeyChord&)> f) override { keys.push_back(std::move(f)); }
		void SubscribeCommands(std::function<void(game::Command, game::ActorId)> f) override { command = std::move(f); }
		void SubscribeWorld(std::function<void(const game::WorldEvent&)> f) override { world.push_back(std::move(f)); }
		void SubscribeVanillaLines(std::function<void(const game::VanillaLine&)> f) override { lines.push_back(std::move(f)); }
		void SubscribeModEvents(std::function<void(const game::ModEvent&)> f) override { mods.push_back(std::move(f)); }

		void PerformAction(const std::string&, game::ActorId, std::function<void(bool, const std::string&)> done) override { done(true, ""); }

		game::VoiceId PlayVoice(game::ActorId, const std::string&, std::string&) override
		{
			voices[nextVoice] = 20;
			return nextVoice++;
		}
		bool VoicePlaying(game::VoiceId v) override { return voices.contains(v) && voices[v]-- > 0; }
		void ReleaseVoice(game::VoiceId v) override { voices.erase(v); }
		bool InGameDialogue(game::ActorId) override { return false; }
		void MouthPhonemes(game::ActorId, std::shared_ptr<const core::lip::Track>, core::GameClock::time_point) override {}
		void MouthEnvelope(game::ActorId, std::vector<float>, double, core::GameClock::time_point) override {}
		void MouthStop(game::ActorId) override {}
		void KeepQuiet(const std::vector<game::ActorId>&, const std::set<game::ActorId>&) override {}
		void ShowSubtitle(const std::string& s, const std::string& t) override { std::printf("   subtitle: %s: %s\n", s.c_str(), t.c_str()); }
		void HideSubtitle() override {}

		void World(const game::WorldEvent& e)
		{
			for (auto& f : world) f(e);
		}

	private:
		bool blocked = false;
	};
}

int main(int argc, char** argv)
{
	std::string folder;
	int soakSeconds = 0;  // --soak N: stay in game N seconds (the reconnect test restarts ULANA meanwhile)
	for (int i = 1; i + 1 < argc; ++i) {
		if (std::strcmp(argv[i], "--file") == 0) folder = argv[i + 1];
		if (std::strcmp(argv[i], "--soak") == 0) soakSeconds = std::atoi(argv[i + 1]);
	}
	core::log::SetSink([](core::log::Level, std::string_view t) { std::printf("   log: %.*s\n", static_cast<int>(t.size()), t.data()); });

	StubGame game;
	core::GameClock clock;
	features::Runtime runtime(game, clock);
	std::map<std::string, int> sent, received;
	std::string lastAdd;  // the data of the last add_character sent
	std::string lastPlayerChanged;  // the data of the last player_changed sent
	features::Runtime::Config config;
	config.mod_version = "scenario";
	if (!folder.empty()) {
		config.transport = "file";
		config.folder = folder;
	}
	bool equipmentSent = false;
	std::vector<core::json> worldUpdates;  // the world context_update data sent (no character)
	core::json hello;                      // the hello_ULANA data
	std::vector<std::string> contextReplies;  // reply_to of each context_update sent as a reply
	config.protocol_log = [&](std::string_view line) {
		std::printf("%.*s\n", static_cast<int>(std::min<std::size_t>(line.size(), 300)), line.data());
		// "<dir> <session> <type> <id> <data>"
		const std::string s(line);
		const auto a = s.find(' '), b = s.find(' ', a + 1), c = s.find(' ', b + 1);
		const std::string type = s.substr(b + 1, c - b - 1);
		(s.rfind("->", 0) == 0 ? sent : received)[type]++;
		if (s.rfind("->", 0) == 0 && type == "add_character") lastAdd = s.substr(s.find(' ', c + 1) + 1);
		if (s.rfind("->", 0) == 0 && type == "player_changed") lastPlayerChanged = s.substr(s.find(' ', c + 1) + 1);
		if (s.rfind("->", 0) == 0 && type == "context_update") {
			auto d = core::json::parse(s.substr(s.find(' ', c + 1) + 1), nullptr, false);
			if (d.is_object() && d.contains("reply_to")) contextReplies.push_back(d.value("reply_to", ""));
			if (d.is_object() && !d.contains("character")) worldUpdates.push_back(std::move(d));
		}
		if (s.rfind("->", 0) == 0 && type == "hello_ULANA") hello = core::json::parse(s.substr(s.find(' ', c + 1) + 1), nullptr, false);
		// Character context: the equipment rides with the facts.
		if (s.rfind("->", 0) == 0 && type == "characters_update" && s.find("Lydia wears Steel Armor, Steel Helmet and Steel Shield. In hand: Steel Sword (right).") != std::string::npos &&
			s.find("Dovahkiin wears Hide Armor. In hand: Iron Sword (right), Flames (left).") != std::string::npos) {
			equipmentSent = true;
		}
	};
	runtime.Install(std::move(config));

	// Data loaded: nothing may be sent before a load.
	for (int i = 0; i < 10; ++i) {
		runtime.Tick();
		std::this_thread::sleep_for(20ms);
	}
	const bool silentBeforeLoad = sent.empty();
	runtime.SessionStart();

	if (soakSeconds > 0) {
		// The reconnect test: every welcome is a (re)connection; each one gets the game's state again.
		int welcomes = 0, updates = 0;
		const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(soakSeconds);
		while (std::chrono::steady_clock::now() < end) {
			runtime.Tick();
			welcomes = received["welcome"];
			updates = sent["characters_update"];
			std::this_thread::sleep_for(20ms);
		}
		runtime.MainMenu();
		std::printf("summary: %d welcomes, %d characters_update\n", welcomes, updates);
		const bool ok = welcomes >= 2 && updates >= welcomes;
		std::printf("%s\n", ok ? "PASS reconnect": "FAIL reconnect (the mod did not connect again with its state)");
		return ok ? 0 : 1;
	}

	auto run = [&](std::chrono::milliseconds a_for, std::function<bool()> a_until = nullptr) {
		const auto end = std::chrono::steady_clock::now() + a_for;
		while (std::chrono::steady_clock::now() < end) {
			runtime.Tick();
			if (a_until && a_until()) return true;
			std::this_thread::sleep_for(20ms);
		}
		return false;
	};

	if (!run(10s, [&] { return runtime.Link().Connected(); })) {
		std::printf("FAIL scenario: ULANA (or the fake ULANA) did not answer\n");
		return 2;
	}
	// Automatic start is off by default: past its settling time, nobody is added by itself.
	run(std::chrono::duration_cast<std::chrono::milliseconds>(features::AutoStart::kSettle) + 1s);
	const bool noAutoStartWhenOff = sent["add_character"] == 0;
	// The player's commands: Add (target Lydia), then Add Followers (Faendal joins).
	game.command(game::Command::kAdd, game::kNoActor);
	run(3s, [&] { return runtime.Roster().Running(); });
	run(1500ms);  // the greeting line: subtitles, line_started / line_finished, positions
	// World context: the place, the hour and the weather at the start; then only what changes.
	std::vector<std::string> worldFails;
	auto worldBlock = [&](std::size_t a_from, const std::string& a_key) -> std::optional<core::json> {
		std::optional<core::json> last;
		for (std::size_t i = a_from; i < worldUpdates.size(); ++i) {
			for (const auto& b : worldUpdates[i]["blocks"]) {
				if (b.value("key", "") == a_key) last = b;
			}
		}
		return last;
	};
	{
		const auto loc = worldBlock(0, "location"), time = worldBlock(0, "time"), weather = worldBlock(0, "weather");
		if (!loc || loc->value("text", "") != "Dragonsreach, Whiterun" || loc->value("priority", 0) != 90 || loc->value("ttl", "") != "conversation")
			worldFails.push_back("the conversation start did not send the location block");
		if (!time || time->value("text", "") != "21:15") worldFails.push_back("the conversation start did not send the time 21:15");
		if (!weather || weather->value("text", "") != "It is snowing.") worldFails.push_back("the conversation start did not send the weather");
		// The minutes alone change nothing; the next hour does, and the time block alone goes.
		std::size_t from = worldUpdates.size();
		game.surroundings.hour = 21.75;
		run(1500ms);
		if (worldUpdates.size() != from) worldFails.push_back("a change of minutes sent the world context");
		game.surroundings.hour = 22.0;
		run(1500ms);
		const auto hour = worldBlock(from, "time");
		if (!hour || hour->value("text", "") != "22:00" || worldBlock(from, "location") || worldBlock(from, "weather"))
			worldFails.push_back("the new hour was not sent alone as 22:00");
		// Indoors: the new place, and the weather block removed (empty text).
		from = worldUpdates.size();
		game.surroundings.place = "The Bannered Mare, Whiterun";
		game.surroundings.sky = core::texts::Sky::kUnknown;
		run(1500ms);
		const auto place = worldBlock(from, "location"), gone = worldBlock(from, "weather");
		if (!place || place->value("text", "") != "The Bannered Mare, Whiterun") worldFails.push_back("the new place was not sent");
		if (!gone || gone->value("text", "x") != "") worldFails.push_back("the weather block was not removed indoors");
		game.surroundings = { "Dragonsreach, Whiterun", 21.25, core::texts::Sky::kSnow };
		run(1500ms);

		// The player's switches (settings_changed world_context): time off, then on again; a kind that is off is
		// neither gathered nor sent, and a change applies at once.
		auto& link = runtime.Link();
		link.Deliver("settings_changed", core::json{ { "world_context", { { "location", true }, { "time", false }, { "weather", true } } } });
		from = worldUpdates.size();
		game.surroundings.hour = 23.0;
		game.surroundings.place = "Jorrvaskr, Whiterun";
		run(1500ms);
		if (worldBlock(from, "time")) worldFails.push_back("the time was sent while switched off");
		if (!worldBlock(from, "location")) worldFails.push_back("the location was not sent with the time switched off");
		from = worldUpdates.size();
		link.Deliver("settings_changed", core::json{ { "world_context", { { "location", true }, { "time", true }, { "weather", true } } } });
		run(300ms);  // within a check interval: at once
		const auto back = worldBlock(from, "time");
		if (!back || back->value("text", "") != "23:00") worldFails.push_back("the time switched on again was not sent at once");
		// request_context: the world blocks that are on, then the characters, the last one the reply.
		link.Deliver("settings_changed", core::json{ { "world_context", { { "location", true }, { "time", true }, { "weather", false } } } });
		from = worldUpdates.size();
		const auto replies = contextReplies.size();
		link.Deliver("request_context", core::json{ { "id", "scenario_ctx" }, { "characters", { "000A2C94" } } });
		run(300ms);
		const auto ctxLoc = worldBlock(from, "location"), ctxWeather = worldBlock(from, "weather");
		if (!ctxLoc || ctxLoc->value("text", "") != "Jorrvaskr, Whiterun" || !worldBlock(from, "time"))
			worldFails.push_back("request_context did not get the world blocks");
		if (ctxWeather) worldFails.push_back("request_context got the weather while switched off");
		if (contextReplies.size() != replies + 1 || contextReplies.back() != "scenario_ctx")
			worldFails.push_back("request_context was not answered once with reply_to");
		link.Deliver("settings_changed", core::json{ { "world_context", core::json::object() } });
		game.surroundings = { "Dragonsreach, Whiterun", 21.25, core::texts::Sky::kSnow };
	}
	game.command(game::Command::kAddCompanions, game::kNoActor);
	run(1s);
	// A pause (game_paused), a menu (input_state), a save (game_saved).
	game.paused = true;
	game.blocker = "menu";
	run(500ms);
	game.paused = false;
	game.blocker.clear();
	run(500ms);
	runtime.Saved("Save 3 - Dovahkiin");
	// Remove a non-participant: nothing is sent.
	const int removesBefore = sent["remove_character"];
	game.actors[0xBEEF] = game.actors[kFaendal];
	game.actors[0xBEEF].facts.name = "Stranger";
	game.actors[0xBEEF].facts.unique_id = "0000BEEF";
	game.target = 0xBEEF;
	game.command(game::Command::kRemove, game::kNoActor);
	run(300ms);
	const bool removeOfOutsiderSilent = sent["remove_character"] == removesBefore;
	// Remove a participant (the player's command): no reason.
	game.target = kFaendal;
	game.command(game::Command::kRemove, game::kNoActor);
	run(1s);
	// Another mod's event, then Lydia knocked out by the game (removed with a roleplay reason).
	for (auto& f : game.mods) f({ "RoleplayEventNeedingReaction", "A dragon roars over the hills.", "Dragons.esp" });
	run(500ms);
	game.World({ game::WorldEvent::Kind::kDowned, kLydia, 0x99, 0, "Lydia", "a bandit" });
	run(1s);
	// A new conversation, ended by the player.
	game.target = kFaendal;
	game.command(game::Command::kAdd, game::kNoActor);
	run(2s);
	game.command(game::Command::kEnd, game::kNoActor);
	run(1s);
	// Automatic start on: a new load starts a conversation with the followers by itself, without a reason.
	runtime.Settings().Assign(core::json{ { core::manifest::id::kAutoStartCompanions, true } });
	const int addsBefore = sent["add_character"];
	runtime.SessionStart();
	run(std::chrono::duration_cast<std::chrono::milliseconds>(features::AutoStart::kSettle) + 3s,
		[&] { return sent["add_character"] > addsBefore; });
	run(1s);
	bool autoStartOk = sent["add_character"] == addsBefore + 1;
	if (autoStartOk) {
		const auto data = core::json::parse(lastAdd, nullptr, false);
		autoStartOk = data.is_object() && !data.contains("reason") && data.value("characters", core::json::array()).size() == 2;
	}
	// Once per load: nothing more after the conversation ends.
	game.command(game::Command::kEnd, game::kNoActor);
	run(std::chrono::duration_cast<std::chrono::milliseconds>(features::AutoStart::kSettle) + 1s);
	autoStartOk = autoStartOk && sent["add_character"] == addsBefore + 1;
	runtime.Settings().Assign(core::json::object());

	// Character switches (monitor_player_switch). The mods rename only the player's base record; the reference
	// keeps a stale display-name override.
	std::vector<std::string> switchFails;
	auto expect = [&](bool a_ok, const char* a_what) {
		if (!a_ok) switchFails.push_back(a_what);
	};
	// A switch is reported kStableTicks ticks after it is first seen, which is within a tick.
	const auto settle = std::chrono::duration_cast<std::chrono::milliseconds>(
		features::PlayerSwitch::kTick * (features::PlayerSwitch::kStableTicks + 2)) + 500ms;
	auto& player = game.actors[kPlayer].facts;
	const int addsBeforeSwitches = sent["add_character"];
	const int removesBeforeSwitches = sent["remove_character"];
	game.playerOverride = "Dovahkiin";
	runtime.Settings().Assign(core::json{ { core::manifest::id::kMonitorPlayerSwitch, true } });
	run(1500ms);
	expect(sent["player_changed"] == 0, "turning monitor_player_switch on reported a switch");
	// Another character, same race and sex, only the base renamed: one switch, with the base name.
	player.name = "Ingrid";
	run(settle);
	expect(game.FactsOf(kPlayer).name == "Ingrid", "the player's name is not the base name");
	expect(sent["player_changed"] == 1, "a same-race switch under a stale display name was not reported once");
	expect(lastPlayerChanged.find("\"Ingrid\"") != std::string::npos && lastPlayerChanged.find("\"Dovahkiin\"") != std::string::npos,
		"player_changed does not carry Dovahkiin -> Ingrid");
	// The name first, the sex and race 1.5 s later: one switch, after both, with the final race.
	player.name = "Brynja";
	run(1500ms);
	player.gender = "female";
	player.race = "Breton";
	run(settle);
	expect(sent["player_changed"] == 2, "a switch with a late race and sex was not reported exactly once");
	expect(lastPlayerChanged.find("\"Breton\"") != std::string::npos, "player_changed does not carry the late race");
	// The race alone: not a switch; the characters are sent again.
	const int updatesBefore = sent["characters_update"];
	player.race = "Imperial";
	run(settle);
	expect(sent["player_changed"] == 2, "a race change with the same name was reported as a switch");
	expect(sent["characters_update"] > updatesBefore, "the new race was not sent with the characters");
	// A load is never a switch.
	player.name = "Hilde";
	runtime.SessionStart();
	run(settle);
	expect(sent["player_changed"] == 2, "a load was reported as a switch");
	// The setting off: no switch, and the player's name is the display name again.
	runtime.Settings().Assign(core::json::object());
	player.name = "Ulfhild";
	run(settle);
	expect(sent["player_changed"] == 2, "a switch was reported with monitor_player_switch off");
	expect(game.FactsOf(kPlayer).name == "Dovahkiin", "with the setting off, the player's name is not the display name");
	expect(sent["add_character"] == addsBeforeSwitches && sent["remove_character"] == removesBeforeSwitches,
		"a switch sent add_character or remove_character");
	// Back to Dovahkiin, a male Nord, for the rest.
	game.playerOverride.clear();
	player.name = "Dovahkiin";
	player.gender = "male";
	player.race = "Nord";
	run(1s);

	// Every other message the mod can send, through the same builders and link, for the schema check.
	auto& link = runtime.Link();
	core::Facts lydia = game.FactsOf(kLydia);
	link.Request("game_event", core::msg::GameEvent("Lydia starts fighting a bandit!", "combat"));
	link.Request("game_event", core::msg::ExternalGameEvent("A bell tolls.", "RoleplayEvent", "", false));
	link.Request("vanilla_line", core::msg::VanillaLine("Lydia", "I am sworn to carry your burdens.", "Dovahkiin"));
	link.Request("player_changed", core::msg::PlayerChanged("Dovahkiin", game.FactsOf(kPlayer), true));
	link.Request("interrupt_speech", core::msg::InterruptSpeech(""));
	link.Request("display_mode", core::msg::DisplayMode(true));
	link.Fact("characters_update", core::msg::CharactersUpdate({ game.FactsOf(kPlayer), lydia }));
	link.Fact("context_update", core::msg::ContextUpdate("000A2C94", { { "equipment", "Lydia wears Steel Armor.", std::nullopt, "" } }));
	run(1500ms);

	// The main menu: goodbye_ULANA.
	runtime.MainMenu();
	run(300ms);

	const std::set<std::string> expected = { "hello_ULANA", "characters_update", "add_character", "remove_character",
		"end_conversation", "game_session", "game_saved", "game_paused", "input_state", "positions", "game_event",
		"line_started", "line_finished", "display_mode", "vanilla_line", "player_changed", "interrupt_speech",
		"context_update", "goodbye_ULANA" };
	bool ok = silentBeforeLoad && removeOfOutsiderSilent && noAutoStartWhenOff && autoStartOk && switchFails.empty();
	for (const auto& f : switchFails) std::printf("FAIL player switch: %s\n", f.c_str());
	{
		const auto caps = hello.value("capabilities", core::json::object()).value("context", core::json::object());
		std::set<std::string> world;
		for (const auto& k : caps.value("world", core::json::array())) world.insert(k.is_string() ? k.get<std::string>() : k.value("key", ""));
		if (world != std::set<std::string>{ "location", "time", "weather" }) worldFails.push_back("hello_ULANA does not declare context.world location, time, weather");
		if (caps.value("characters", core::json::array()).empty()) worldFails.push_back("hello_ULANA lost context.characters");
	}
	for (const auto& f : worldFails) std::printf("FAIL world context: %s\n", f.c_str());
	ok = ok && worldFails.empty();
	if (!noAutoStartWhenOff) std::printf("FAIL a conversation started by itself with the automatic start off\n");
	if (!autoStartOk) std::printf("FAIL automatic start: expected one add_character of both followers, no reason (last: %s)\n", lastAdd.c_str());
	if (!equipmentSent) {
		std::printf("FAIL characters_update never carried the equipment context\n");
		ok = false;
	}
	if (!silentBeforeLoad) std::printf("FAIL something was sent before the load\n");
	if (!removeOfOutsiderSilent) std::printf("FAIL Remove on a non-participant sent a request\n");
	for (const auto& t : expected) {
		if (!sent.contains(t) && t != "game_session") {
			std::printf("FAIL never sent: %s\n", t.c_str());
			ok = false;
		}
	}
	for (const auto& t : { "welcome", "conversation_started", "npc_line", "result" }) {
		if (!received.contains(t)) {
			std::printf("FAIL never received: %s\n", t);
			ok = false;
		}
	}
	std::printf("summary: sent");
	for (const auto& [t, n] : sent) std::printf(" %s=%d", t.c_str(), n);
	std::printf("\n%s\n", ok ? "PASS scenario" : "FAIL scenario");
	return ok ? 0 : 1;
}
