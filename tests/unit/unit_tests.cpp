// SPDX-License-Identifier: MIT
//
// Unit tests of the game-free code (src/core, src/link/State). No game, no network.
//   unit_tests.exe                       runs every test; exit code 0 = all passed
//   unit_tests.exe --print-mod-settings  prints the manifest's mod_settings (for profile/skyrim_se/game.json)

#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "core/Address.h"
#include "core/Clock.h"
#include "core/Facts.h"
#include "core/Keys.h"
#include "core/LipTrack.h"
#include "core/Manifest.h"
#include "core/Messages.h"
#include "core/Roster.h"
#include "core/Session.h"
#include "core/Settings.h"
#include "core/Space.h"
#include "core/Texts.h"
#include "core/Wav.h"
#include "link/State.h"
#include "SchemaCheck.h"

using core::json;
using namespace std::literals;
namespace fs = std::filesystem;
namespace manifest = core::manifest;

namespace
{
	int g_failed = 0;
	int g_checks = 0;
	const char* g_test = "";

	void Check(bool a_ok, const std::string& a_what)
	{
		++g_checks;
		if (!a_ok) {
			++g_failed;
			std::printf("FAIL [%s] %s\n", g_test, a_what.c_str());
		}
	}

	template <class A, class B>
	void Equal(const A& a_got, const B& a_want, const std::string& a_what)
	{
		Check(a_got == a_want, a_what);
	}

	fs::path Source(const char* a_rel) { return fs::path(ULANA_SOURCE_DIR) / a_rel; }

	json ReadJson(const fs::path& a_path)
	{
		std::ifstream in(a_path, std::ios::binary);
		return json::parse(in, nullptr, false);
	}

	std::string ReadText(const fs::path& a_path)
	{
		std::ifstream in(a_path, std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
	}

	// ---- tests ----

	void SessionIds()
	{
		const auto id = core::MakeSessionId("sk", 0x123456789AULL);
		Equal(id, std::string("sk123456789a"), "session id format");
		Check(core::ValidSessionId(id, "sk"), "valid session id");
		Check(!core::ValidSessionId("sk12", "sk"), "short id is invalid");
		Check(core::NewSessionId("sk") != core::NewSessionId("sk"), "new ids differ");
		Check(core::ValidSessionId(core::NewSessionId("sk"), "sk"), "new id is valid");
	}

	void Utf8AndNames()
	{
		Equal(core::ToUtf8("caf\xE9"), std::string("caf\xC3\xA9"), "cp1252 to UTF-8");
		Equal(core::ToUtf8("caf\xC3\xA9"), std::string("caf\xC3\xA9"), "UTF-8 kept");
		Equal(core::SanitizeName("  Lydia \n"), std::string("Lydia"), "name trimmed");
		Equal(core::SanitizeName(std::string(150, 'a')).size(), std::size_t(100), "name cut to 100 code points");
		Equal(core::LocalFormId(0xFE012ABC), core::LocalFormId(0xFE012ABC), "form id stable");
		// The player's name: a character-switching mod renamed the base under a stale display-name override.
		Equal(core::PlayerName("Dovahkiin", "Ingrid", true), std::string("Ingrid"), "switching: the base name wins");
		Equal(core::PlayerName("Dovahkiin", "", true), std::string("Dovahkiin"), "switching: display name when the base has none");
		Equal(core::PlayerName("Dovahkiin", "Ingrid", false), std::string("Dovahkiin"), "not switching: the display name");
	}

	void Keys()
	{
		const auto k = core::ParseKey("Shift+KeyG");
		Check(k && k->shift && !k->ctrl && k->code == 0x22, "Shift+KeyG");
		const auto altGr = core::ParseKey("AltGr+KeyK");
		Check(altGr && altGr->altGr && !altGr->alt && !altGr->ctrl && altGr->code == 0x25, "AltGr+KeyK");
		const auto pressed = [](const char* a_code, const core::HeldModifiers& a_held) {
			return core::PressedChord(core::KeyCode(a_code), a_held);
		};
		Check(pressed("KeyK", { .rightAlt = true }) == altGr, "right Alt is AltGr");
		Check(pressed("KeyK", { .leftCtrl = true, .rightAlt = true }) == altGr, "AltGr with the left Ctrl Windows adds");
		Check(pressed("KeyK", { .leftAlt = true }) == core::ParseKey("Alt+KeyK"), "left Alt is Alt");
		Check(pressed("KeyK", { .leftCtrl = true, .leftAlt = true }) == core::ParseKey("Ctrl+Alt+KeyK"), "Ctrl+Alt is not AltGr");
		Check(pressed("KeyK", { .rightCtrl = true, .rightAlt = true }) == core::ParseKey("Ctrl+AltGr+KeyK"), "right Ctrl + AltGr");
		Check(pressed("KeyK", { .shift = true, .leftCtrl = true, .rightAlt = true }) == core::ParseKey("Shift+AltGr+KeyK"), "Shift+AltGr");
		Check(pressed("KeyK", {}) == core::ParseKey("KeyK"), "no modifier");
		Check(pressed("AltRight", { .leftCtrl = true, .rightAlt = true }) == core::ParseKey("AltRight"), "AltGr alone as the key");
		Check(!core::ParseKey("").has_value(), "empty key is unbound");
		Check(!core::ParseKey("NoSuchKey").has_value(), "unknown key");
		// Every key is unassigned until the player picks one.
		for (const auto& s : manifest::Settings()) {
			if (s.type != manifest::Type::kKey) continue;
			Equal(s.default_value.get<std::string>(), std::string(), std::string(s.id) + " is unassigned by default");
		}
	}

	void ManifestMatchesProfile()
	{
		const auto game = ReadJson(Source("profile/skyrim_se/game.json"));
		Check(game.is_object(), "game.json parses");
		Equal(game.value("id", ""), std::string(manifest::kGameId), "game id");
		Check(game["mod_settings"] == manifest::ModSettingsJson(), "game.json mod_settings equal the manifest's");
		// Every declared action has its profile file, and the reverse.
		std::set<std::string> files;
		for (const auto& f : fs::directory_iterator(Source("profile/skyrim_se/actions"))) {
			const auto a = ReadJson(f.path());
			files.insert(a.value("identifier", ""));
			Equal(a.value("identifier", "") + ".json", f.path().filename().string(), "action file named by its identifier");
		}
		std::set<std::string> declared(manifest::Actions().begin(), manifest::Actions().end());
		Check(files == declared, "actions/*.json match the declared actions");
		// Shared setting ids and defaults.
		auto def = [](const char* id) { return manifest::FindSetting(id)->default_value; };
		Equal(def(manifest::id::kAddCompanionsRadiusM).get<double>(), 50.0, "add_companions_radius_m default");
		Equal(def(manifest::id::kEarshotM).get<double>(), 100.0, "earshot_m default");
		Equal(*manifest::FindSetting(manifest::id::kEarshotM)->min, 0.0, "earshot_m can be 0 (off)");
		Check(manifest::FindSetting("show_refusals") == nullptr, "no show_refusals");
	}

	void SettingsCoerce()
	{
		core::Settings s;
		std::vector<std::string> notified;
		s.OnChanged([&](const std::vector<std::string>& c) { notified = c; });
		Equal(s.Text(manifest::id::kAddKey), std::string(), "add_key: not assigned by default");
		auto changed = s.Assign(json{ { "earshot_m", 500 }, { "target_mode", "nonsense" }, { "add_key", "KeyJ" } });
		Equal(s.Float(manifest::id::kEarshotM), 200.0, "earshot clamped");
		Equal(s.Text(manifest::id::kTargetMode), std::string(manifest::kTargetDialogueFirst), "bad choice ignored");
		Equal(s.Text(manifest::id::kAddKey), std::string("KeyJ"), "key applied");
		Check(notified == changed && !changed.empty(), "listener told the changes");
		changed = s.Assign(json::object());
		Equal(s.Text(manifest::id::kAddKey), std::string(), "a welcome without the value: back to the default");
		Equal(s.Float(manifest::id::kEarshotM), 100.0, "earshot back to default");
		const auto entries = core::BlacklistEntries("Dragonborn; arrow in the knee");
		Check(core::Blacklisted("I took an Arrow in the knee", entries), "blacklist matches, any case");
		Check(!core::Blacklisted("Hello there", entries), "blacklist ignores others");
	}

	void RosterAndAddress()
	{
		core::Roster r;
		r.Started(json::array({ "Lydia", "00012345" }));
		Check(r.Running(), "running");
		const auto conversation = r.Conversation();
		core::Facts f;
		f.name = "Lydia";
		f.unique_id = "000A2C94";
		Equal(core::Who(f), std::string("000A2C94"), "who = unique id");
		Check(r.Contains(f), "contains by name");
		Equal(r.AddressesOf(f).front(), std::string("Lydia"), "name first");
		r.Removed("Lydia");
		Check(!r.Contains(f), "removed");
		r.RememberName("00012345", "Faendal");
		Equal(r.NameOf("00012345"), std::string("Faendal"), "remembered name");
		r.Added("Faendal");
		Equal(r.Conversation(), conversation, "an add to the running conversation: the same conversation");
		r.Ended();
		r.Added("Faendal");
		Check(r.Conversation() > conversation + 1, "ended, then a new one by an add: another conversation");
		// Player switches: Kenneth (player) with Talvir and Eleana, then Kenneth -> Talvir -> Eleana.
		core::Roster sw;
		sw.PlayerSwitched("Kenneth", f);
		Check(!sw.Running() && sw.All().empty(), "a switch outside a conversation changes nothing");
		sw.Started(json::array({ "Talvir", "Eleana" }));
		core::Facts talvir;
		talvir.name = "Talvir";
		core::Facts eleana;
		eleana.name = "Eleana";
		core::Facts kenneth;
		kenneth.name = "Kenneth";
		sw.PlayerSwitched("Kenneth", talvir);
		Check(sw.Contains(kenneth) && !sw.Contains(talvir) && sw.Contains(eleana), "swap: the old player is a participant, the new one is not");
		sw.PlayerSwitched("Talvir", eleana);
		Check(sw.Contains(kenneth) && sw.Contains(talvir) && !sw.Contains(eleana) && sw.All().size() == 2, "second swap: Kenneth and Talvir");
		core::Facts hilde;
		hilde.name = "Hilde";
		sw.PlayerSwitched("Eleana", hilde);
		Check(sw.Contains(eleana) && sw.All().size() == 3, "a non-participant steps in: the old player stays as a participant");
		// ULANA's switch delay (1 s here): only the last of several switches within it applies, from the
		// character before the first; none when back on that one.
		using namespace std::chrono_literals;
		const auto t0 = core::Roster::SteadyTime{} + 100s;
		core::Facts talvirP = talvir;
		core::Facts hildeP = hilde;
		core::Facts kennethP = kenneth;
		core::Roster d;
		d.Started(json::array({ "Talvir", "Eleana" }));
		d.SwitchReported("Kenneth", hildeP, 1.0, t0);
		d.Tick(t0 + 500ms);
		Check(d.SwitchPending() && !d.Contains(kenneth) && d.Contains(talvir), "within the delay: the old roles hold");
		d.SwitchReported("Hilde", talvirP, 1.0, t0 + 700ms);
		d.Tick(t0 + 1500ms);
		Check(d.SwitchPending() && !d.Contains(kenneth), "a new switch restarts the delay");
		d.Tick(t0 + 1700ms);
		Check(!d.SwitchPending() && d.Contains(kenneth) && d.Contains(eleana) && !d.Contains(talvir) && !d.Contains(hilde) && d.All().size() == 2,
			"Kenneth -> Hilde -> Talvir within the delay: Eleana, Kenneth (Hilde never added)");
		core::Roster back;
		back.Started(json::array({ "Talvir", "Eleana" }));
		back.SwitchReported("Kenneth", hildeP, 1.0, t0);
		back.SwitchReported("Hilde", kennethP, 1.0, t0 + 300ms);
		back.Tick(t0 + 2s);
		Check(!back.SwitchPending() && back.Contains(talvir) && back.Contains(eleana) && back.All().size() == 2,
			"Kenneth -> Hilde -> Kenneth: nothing changes");
		core::Roster now;
		now.Started(json::array({ "Talvir", "Eleana" }));
		now.SwitchReported("Kenneth", talvirP, 0.0, t0);
		Check(!now.SwitchPending() && now.Contains(kenneth) && !now.Contains(talvir), "a delay of 0: at once");
		core::Roster ended;
		ended.Started(json::array({ "Talvir" }));
		ended.SwitchReported("Kenneth", talvirP, 1.0, t0);
		ended.Ended();
		ended.Started(json::array({ "Talvir" }));
		ended.Tick(t0 + 2s);
		Check(!ended.SwitchPending() && ended.Contains(talvir) && !ended.Contains(kenneth), "a conversation ending drops a pending switch");
		core::Roster idle;
		idle.SwitchReported("Kenneth", talvirP, 0.0, t0);
		Check(!idle.Running() && !idle.SwitchPending(), "a switch outside a conversation is not kept");
		r.Ended();
		Check(!r.Running() && r.All().empty(), "ended");
	}

	void Texts()
	{
		using namespace core::texts;
		Equal(Killed("Lydia", "a bandit"), std::string("Lydia was killed by a bandit."), "killed");
		Equal(Killed("Lydia", ""), std::string("Lydia died."), "died without killer");
		Equal(KnockedOut("Lydia", ""), std::string("Lydia was knocked unconscious."), "knocked out");
		Equal(OutOfEarshot("Lydia"), std::string("Lydia is out of earshot."), "earshot");
		Equal(CannotDoThatNow("Lydia"), std::string("Lydia cannot do that now."), "action failed");
		// Roleplay sentences: a capital first, a full stop last.
		for (const auto& t : { Killed("A", "B"), Died("A"), KnockedOut("A", "B"), OutOfEarshot("A"), HasLeft("A"), CannotDoThatNow("A") }) {
			Check(!t.empty() && std::isupper(static_cast<unsigned char>(t.front())) && t.back() == '.', "roleplay sentence: " + t);
		}
		Equal(Equipment("Lydia", { "Steel Armor", "Steel Boots", "Steel Helmet" }, "Steel Sword", "Flames"),
			std::string("Lydia wears Steel Armor, Steel Boots and Steel Helmet. In hand: Steel Sword (right), Flames (left)."), "equipment");
		Equal(Equipment("Lydia", { "Steel Armor" }, "Daedric Bow", "Daedric Bow"), std::string("Lydia wears Steel Armor. In hand: Daedric Bow."), "two-handed: once");
		Equal(Equipment("Lydia", {}, "", "Torch"), std::string("Lydia wears no armor or clothing. In hand: Torch (left)."), "nothing worn");
		Equal(Equipment("Lydia", { "Steel Armor", "Steel Boots" }, "", ""), std::string("Lydia wears Steel Armor and Steel Boots."), "empty hands: not told");
		const std::vector<std::string> many(12, "Ring");
		Check(Equipment("A", many, "", "").ends_with("Ring and more."), "at most 10 worn items");
		// World context.
		Equal(GameHour(21.25), std::string("21:15"), "hour with minutes");
		Equal(GameHour(7.0), std::string("7:00"), "an hour without a leading zero");
		Equal(GameHour(23.999), std::string("23:59"), "minutes truncated");
		Equal(GameHour(24.0), std::string("0:00"), "24 is midnight");
		Equal(GameHour(-1), std::string(), "not an hour");
		Equal(Weather(Sky::kSnow), std::string("It is snowing."), "snow");
		Equal(Weather(Sky::kClear), std::string("The sky is clear."), "clear");
		Equal(Weather(Sky::kUnknown), std::string(), "no sky");
	}

	void MessagesBuild()
	{
		core::Facts p;
		p.name = "Dovahkiin";
		p.gender = "male";
		p.is_player = true;
		core::Facts n;
		n.name = "Lydia";
		n.gender = "female";
		n.unique_id = "000A2C94";
		const auto add = core::msg::AddCharacter({ n });
		Check(!add.contains("reason"), "add_character never carries a reason");
		Equal(add["characters"][0]["name"].get<std::string>(), std::string("Lydia"), "add_character character");
		Check(!core::msg::RemoveCharacter({ "Lydia" }, "").contains("reason"), "the player's remove: no reason");
		Equal(core::msg::RemoveCharacter({ "Lydia" }, "Lydia has left.")["reason"].get<std::string>(), std::string("Lydia has left."), "game's remove: reason");
		Check(core::msg::EndConversation("") == json::object(), "the player's end: {}");
		Check(!core::msg::InputState(true, "menu").contains("reason"), "allowed input has no reason");
		const auto ext = core::msg::ExternalGameEvent("A dragon!", "RoleplayEvent", "", false);
		Equal(ext["source"].get<std::string>(), std::string("unknown"), "unknown source");
		core::msg::Position a{ "Lydia", { 1, 2, 3 }, core::Vec3{ 1, 2, 3 }, 3.7 };
		core::msg::Position b{ "Faendal", { 1, 2, 3 }, std::nullopt, -1 };
		Equal(core::msg::Positions({ a })["reference"].get<std::string>(), std::string("camera"), "all camera: camera");
		Equal(core::msg::Positions({ a, b })["reference"].get<std::string>(), std::string("player"), "one without camera: player");
		Check(core::msg::Target(std::nullopt)["who"].is_null(), "no target: null");
		Equal(core::msg::PlayerChanged("Old", p, true)["new"]["is_player"].get<bool>(), true, "player_changed new is the player");
		n.flags = { "follower" };
		Check(!core::ToJson(n).contains("flags"), "flags are the mod's own: never sent");
		n.context = { { "mood", "Lydia is calm.", 2, "conversation" }, { "", "no key", std::nullopt, "" } };
		const auto c = core::ToJson(n)["context"];
		Check(c.size() == 1 && c[0]["key"] == "mood" && c[0]["priority"] == 2 && c[0]["ttl"] == "conversation", "context blocks (no key: dropped)");
	}

	// Every builder's output against ULANA's protocol schemas (ULANA_SCHEMAS, else the ULANA repository beside the
	// user's Documents). Skipped, with a notice, when the schemas are not on this machine.
	void MessagesMatchSchemas()
	{
		fs::path dir;
		if (const char* env = std::getenv("ULANA_SCHEMAS")) dir = env;
		else if (const char* home = std::getenv("USERPROFILE")) dir = fs::path(home) / "Documents" / "ULANA" / "protocol" / "schemas";
		if (dir.empty() || !fs::is_directory(dir)) {
			std::printf("SKIP schemas not found (set ULANA_SCHEMAS)\n");
			return;
		}
		auto check = [&](const char* type, const json& data) {
			const auto s = ReadJson(dir / (std::string(type) + ".schema.json"));
			Check(s.is_object(), std::string(type) + ".schema.json readable");
			if (!s.is_object()) return;
			const auto error = schema::Check(data, s, s);
			Check(error.empty(), std::string(type) + " " + core::Dump(data) + ": " + error);
		};
		{
			// The checker itself rejects a wrong message.
			const auto s = ReadJson(dir / "add_character.schema.json");
			Check(!schema::Check(json{ { "characters", { { { "name", "Lydia" }, { "gender", "x" } } } } }, s, s).empty(), "a bad gender is rejected");
			Check(!schema::Check(json{ { "characters", json::array() } }, s, s).empty(), "an empty list is rejected");
		}
		core::Facts p;
		p.name = "Dovahkiin";
		p.gender = "male";
		p.race = "Nord";
		p.is_player = true;
		core::Facts n;
		n.name = "Lydia";
		n.gender = "female";
		n.unique_id = "000A2C94";
		n.template_id = "000A2C8E";
		n.voice_hint = "FemaleEvenToned";
		n.flags = { "follower", "essential" };
		n.distance_m = 3.25;
		n.context = { { "mood", "Lydia is calm.", 2, "conversation" } };
		check("characters_update", core::msg::CharactersUpdate({ p, n }));
		check("add_character", core::msg::AddCharacter({ n }));
		check("remove_character", core::msg::RemoveCharacter({ "000A2C94" }, ""));
		check("remove_character", core::msg::RemoveCharacter({ "Lydia" }, core::texts::OutOfEarshot("Lydia")));
		check("end_conversation", core::msg::EndConversation(""));
		check("end_conversation", core::msg::EndConversation(core::texts::Died("Dovahkiin")));
		check("game_session", core::msg::GameSession(core::NewSessionId(manifest::kSessionPrefix), true));
		check("game_saved", core::msg::GameSaved("Save 3", 1.0e12));
		check("game_paused", core::msg::GamePaused(true));
		check("input_state", core::msg::InputState(false, "menu"));
		check("input_state", core::msg::InputState(true, ""));
		check("player_changed", core::msg::PlayerChanged("Dovahkiin", p, true));
		check("positions", core::msg::Positions({ { "Lydia", { 1, 0.5, 2 }, core::Vec3{ 0.2, 0.5, 2.2 }, 2.3 } }));
		check("positions", core::msg::Positions({ { "Lydia", { 1, 0.5, 2 }, std::nullopt, -1 } }));
		for (const auto& e : manifest::EventKinds()) check("game_event", core::msg::GameEvent("Lydia hits a bandit.", e.kind));
		check("game_event", core::msg::ExternalGameEvent("A dragon roars.", "RoleplayEventNeedingReaction", "Dragons.esp", true));
		check("vanilla_line", core::msg::VanillaLine("Lydia", "I am sworn to carry your burdens.", "Dovahkiin"));
		auto reply = core::msg::ActionResult("follow", "000A2C94", false, core::texts::CannotDoThatNow("Lydia"));
		reply["reply_to"] = "sk0000000001_000001";
		check("action_result", reply);
		check("display_mode", core::msg::DisplayMode(false));
		auto target = core::msg::Target(std::string("000A2C94"));
		target["reply_to"] = "u_000001";
		check("target", target);
		check("line_started", core::msg::LineStarted(3));
		check("line_finished", core::msg::LineFinished(3));
		check("interrupt_speech", core::msg::InterruptSpeech(""));
		check("context_update", core::msg::ContextUpdate("000A2C94", { { "equipment", "Lydia wears Steel Armor.", std::nullopt, "" } }));
		check("context_update", core::msg::ContextUpdate("", {}));
		check("context_update", core::msg::ContextUpdate("", { { "location", "Dragonsreach, Whiterun", 90, "conversation" },
			{ "time", "21:15", 80, "conversation" }, { "weather", "", 60, "conversation" } }));
	}

	void MessagesParse()
	{
		const auto l = core::msg::ParseNpcLine(json{ { "line_id", 7 }, { "speaker", "Lydia" }, { "text", "Hi" }, { "part", 1 }, { "parts", 2 },
			{ "envelope", { { "rate_hz", 50 }, { "values", { 0.1, 0.5 } } } } });
		Check(l && l->line_id == 7 && l->parts == 2 && l->envelope.values.size() == 2, "npc_line parsed");
		Check(!core::msg::ParseNpcLine(json{ { "speaker", "Lydia" } }), "npc_line without line_id rejected");
		const auto pl = core::msg::ParsePlayerLine(json{ { "speaker", "Me" }, { "text", "Hi" } });
		Check(pl && !pl->has_line_id, "text-only player_line");
		const auto ph = core::msg::ParseLinePhonemes(json{ { "line_id", 3 }, { "reason", "late" } });
		Check(ph && ph->file.empty() && ph->reason == "late", "line_phonemes reason");
		Check(!core::msg::ParseAction(json{ { "action", "follow" } }), "action without actor rejected");
		const auto r = core::msg::ParseResult(json{ { "code", "done" }, { "items", { { { "who", "Lydia" }, { "code", "done" } } } } });
		Check(r.code == "done" && r.items.size() == 1, "result parsed");
	}

	void LinkState()
	{
		link::State s;
		s.Welcome(json{ { "tracked_events", { { "combat", true } } }, { "enabled_actions", { "follow" } }, { "mod_settings", { { "earshot_m", 0 } } } });
		Check(s.Tracked("combat") && !s.Tracked("spell"), "tracked events (missing = off)");
		Check(s.ActionEnabled("follow") && !s.ActionEnabled("inventory"), "enabled actions");
		Check(s.ExternalEvents(), "external events default on");
		Equal(s.GameSubtitles(), std::string("game_only"), "subtitles default");
		s.Changed(json{ { "external_events", false }, { "game_subtitles", "overlay_only" }, { "nearby_npcs", { { "npcs", 4 } } } });
		Check(!s.ExternalEvents() && s.GameSubtitles() == "overlay_only" && s.Nearby() && s.Nearby()->npcs == 4, "settings_changed merged");
		Check(s.Tracked("combat"), "settings_changed keeps the rest");
		s.Changed(json{ { "nearby_npcs", nullptr } });
		Check(!s.Nearby(), "nearby_npcs null stops reporting");
		s.Welcome(json::object());
		Check(!s.Tracked("combat") && s.ExternalEvents() && s.ModSettings().empty(), "a welcome starts over");
		Check(s.ContextEnabled("mood", true) && s.ContextEnabled("mood", false), "no character_context: every key on");
		s.Welcome(json{ { "character_context", { { "player", { { "mood", true }, { "inventory", false } } }, { "npcs", { { "mood", true }, { "inventory", true } } } } } });
		Check(s.ContextEnabled("mood", true) && !s.ContextEnabled("inventory", true) && s.ContextEnabled("inventory", false), "character_context per kind");
		Check(s.ContextEnabled("quest", true), "a key not listed is on");
		s.Changed(json{ { "character_context", { { "player", { { "mood", true }, { "inventory", true } } }, { "npcs", { { "mood", false }, { "inventory", true } } } } } });
		Check(s.ContextEnabled("inventory", true) && !s.ContextEnabled("mood", false), "settings_changed replaces the choices");
		s.Changed(json{ { "external_events", true } });
		Check(!s.ContextEnabled("mood", false), "settings_changed without character_context keeps them");
		// World context: the same rule (ulana_world_context_enabled).
		Check(s.WorldContextEnabled("location") && s.WorldContextEnabled("weather"), "no world_context: every kind on");
		s.Changed(json{ { "world_context", { { "location", true }, { "time", false }, { "weather", true } } } });
		Check(s.WorldContextEnabled("location") && !s.WorldContextEnabled("time") && s.WorldContextEnabled("weather"), "world_context per kind");
		s.Changed(json{ { "world_context", { { "location", false } } } });
		Check(!s.WorldContextEnabled("location") && s.WorldContextEnabled("time"), "settings_changed replaces the world choices");
		s.Changed(json{ { "external_events", true } });
		Check(!s.WorldContextEnabled("location"), "settings_changed without world_context keeps them");
		s.Welcome(json::object());
		Check(s.WorldContextEnabled("location"), "a welcome starts over: every kind on");
		s.Welcome(json::object());
		Check(s.ContextEnabled("mood", false), "a welcome without character_context: every key on");
		Equal(s.SwitchDebounceS(), 1.0, "switch delay: ULANA's default before it is told");
		s.Welcome(json{ { "switch_debounce_s", 2.5 } });
		Equal(s.SwitchDebounceS(), 2.5, "switch delay from the welcome");
		s.Changed(json{ { "switch_debounce_s", 0 } });
		Equal(s.SwitchDebounceS(), 0.0, "switch delay from settings_changed (0 = at once)");
		s.Changed(json{ { "switch_debounce_s", -1 } });
		Equal(s.SwitchDebounceS(), 0.0, "a negative switch delay is ignored");
		s.Changed(json{ { "external_events", true } });
		Equal(s.SwitchDebounceS(), 0.0, "settings_changed without the delay keeps it");
	}

	void LipTrackExample()
	{
		std::string error;
		const auto track = core::lip::Load((Source("tests/unit/example.ulana.ls")).string(), error);
		Check(track != nullptr, "example.ulana.ls loads: " + error);
		if (!track) return;
		Equal(track->durationMs, 1240, "duration");
		Equal(track->keys.size(), std::size_t(12), "keys");
		core::lip::Weights w;
		Check(core::lip::WeightsAt(*track, 600, w), "a face mid-line");
		Check(!core::lip::WeightsAt(*track, 5000, w), "over after its end");
		Check(core::lip::EnvelopeAt({ 0.0f, 1.0f }, 10.0, 0.05) > 0.4, "envelope interpolated");
		Check(core::lip::EnvelopeAt({ 0.0f, 1.0f }, 10.0, 1.0) < 0, "envelope over");
	}

	void WavLength()
	{
		std::string w = "RIFF\0\0\0\0WAVEfmt \x10\0\0\0"s;
		auto put32 = [&](std::uint32_t v) { for (int i = 0; i < 4; ++i) w.push_back(static_cast<char>((v >> (8 * i)) & 0xFF)); };
		w += std::string("\x01\x00\x01\x00", 4);  // PCM, mono
		put32(16000);                             // sample rate
		put32(32000);                             // byte rate
		w += std::string("\x02\x00\x10\x00", 4);  // block align, 16 bits
		w += "data";
		put32(16000);
		w += std::string(16000, '\0');
		Check(std::abs(core::WavDurationS(w) - 0.5) < 1e-9, "0.5 s wav");
		Check(core::WavDurationS("not a wav") < 0, "not a wav");
	}

	void SpaceFrames()
	{
		// Facing north (0): east is right, north is forward.
		auto r = core::ToFrame({ 1, 0, 0 }, 0);
		Check(std::abs(r.x - 1) < 1e-9 && std::abs(r.z) < 1e-9, "east is right when facing north");
		auto f = core::ToFrame({ 0, 1, 2 }, 0);
		Check(std::abs(f.z - 1) < 1e-9 && std::abs(f.y - 2) < 1e-9, "north is forward, z is up");
		// Facing east (pi/2): north is on the left.
		auto l = core::ToFrame({ 0, 1, 0 }, std::acos(-1.0) / 2);
		Check(std::abs(l.x + 1) < 1e-9, "north is left when facing east");
	}

	void Clock()
	{
		core::GameClock c;
		const auto t0 = core::GameClock::time_point{} + std::chrono::seconds(10);
		Check(c.Update(true, t0), "pause");
		Check(c.Now(t0 + std::chrono::seconds(5)) == c.Now(t0), "frozen while paused");
		Check(c.Update(false, t0 + std::chrono::seconds(5)), "resume");
		Check(c.Now(t0 + std::chrono::seconds(6)) == t0 + std::chrono::seconds(1), "paused span left out");
	}

	void CleanSources()
	{
		// No dates, owner names, spec ids or document paths in the source.
		const std::vector<std::string> bad = { "C-0", "C-1", "C-2", "FR-0", "Q-6", "feature 008", "RPGTox", "protocol/lipsync", "specs/" };
		for (const auto* dir : { "src", "tests", "tools", "game_data/scripts" }) {
			for (const auto& f : fs::recursive_directory_iterator(Source(dir))) {
				if (!f.is_regular_file()) continue;
				const auto ext = f.path().extension().string();
				if (ext != ".cpp" && ext != ".h" && ext != ".ps1" && ext != ".py" && ext != ".psc" && ext != ".inc") continue;
				if (f.path().filename() == "unit_tests.cpp") continue;
				const auto text = ReadText(f.path());
				for (const auto& b : bad) Check(text.find(b) == std::string::npos, f.path().filename().string() + " contains " + b);
			}
		}
	}
}

int main(int argc, char** argv)
{
	using namespace std::literals;
	if (argc > 1 && argv[1] == "--print-mod-settings"s) {
		std::printf("%s\n", manifest::ModSettingsJson().dump(2).c_str());
		return 0;
	}
	const std::vector<std::pair<const char*, std::function<void()>>> tests = {
		{ "session ids", SessionIds },
		{ "utf-8 and names", Utf8AndNames },
		{ "keys", Keys },
		{ "manifest = profile", ManifestMatchesProfile },
		{ "settings", SettingsCoerce },
		{ "roster", RosterAndAddress },
		{ "texts", Texts },
		{ "message builders", MessagesBuild },
		{ "message parsers", MessagesParse },
		{ "messages = schemas", MessagesMatchSchemas },
		{ "link state", LinkState },
		{ "lip track", LipTrackExample },
		{ "wav", WavLength },
		{ "space", SpaceFrames },
		{ "clock", Clock },
		{ "clean sources", CleanSources },
	};
	for (const auto& [name, fn] : tests) {
		g_test = name;
		const int before = g_failed;
		fn();
		std::printf("%s %s\n", g_failed == before ? "PASS" : "FAIL", name);
	}
	std::printf("%d checks, %d failed\n", g_checks, g_failed);
	return g_failed == 0 ? 0 : 1;
}
