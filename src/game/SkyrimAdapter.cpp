// SPDX-License-Identifier: MIT
#include "game/SkyrimAdapter.h"

#include <Windows.h>

#include "game/Actions.h"
#include "game/Forms.h"
#include "game/Hooks.h"
#include "game/LipSync.h"
#include "game/Sources.h"
#include "game/Voices.h"

namespace game
{
	namespace
	{
		constexpr double kMetersPerUnit = 0.01428;  // 1 unit = 1.428 cm

		struct VoiceRow
		{
			const char* file;
			std::uint32_t local;
			const char* edid;
		};
		constexpr VoiceRow kVanillaVoices[] = {
#include "game/VoiceTypes.inc"
		};

		// The Papyrus natives' subscriber: ULANA.Command(n) from the powers / spells, ULANA.DialogueCommand(actor, n)
		// from ULANA.esp's dialogue lines.
		std::function<void(Command, ActorId)> g_command;

		void PapyrusCommand(RE::StaticFunctionTag*, std::int32_t a_command)
		{
			if (a_command < 1 || a_command > 4) return;
			// Natives run on a Papyrus thread: the work goes to the main thread.
			SKSE::GetTaskInterface()->AddTask([a_command] {
				if (g_command) g_command(static_cast<Command>(a_command), kNoActor);
			});
		}

		void PapyrusDialogueCommand(RE::StaticFunctionTag*, RE::Actor* a_speaker, std::int32_t a_command)
		{
			if (!a_speaker || (a_command != 1 && a_command != 2)) return;
			const ActorId id = a_speaker->GetFormID();
			SKSE::GetTaskInterface()->AddTask([id, a_command] {
				if (g_command) g_command(static_cast<Command>(a_command), id);
			});
		}

		bool RegisterPapyrus(RE::BSScript::IVirtualMachine* a_vm)
		{
			a_vm->RegisterFunction("Command", "ULANA", PapyrusCommand);
			a_vm->RegisterFunction("DialogueCommand", "ULANA", PapyrusDialogueCommand);
			return true;
		}

		bool IsTemporary(std::uint32_t a_formId) { return (a_formId >> 24) == 0xFF; }

		bool Usable(RE::Actor* a_actor) { return a_actor && !a_actor->IsDeleted() && !a_actor->IsDisabled() && a_actor->Is3DLoaded(); }

		std::string ShownName(RE::Actor* a_actor)
		{
			const char* n = a_actor ? a_actor->GetDisplayFullName() : nullptr;
			return core::SanitizeName(n ? n : "");
		}

		// The player's name: the base record's when monitor_player_switch is on (character-switching mods rename
		// only the base), else ShownName. NPCs always use ShownName (Real Names Extended, renamed followers).
		std::string PlayerName(RE::PlayerCharacter* a_player)
		{
			if (!a_player) return {};
			const auto base = a_player->GetActorBase();
			const char* b = base ? base->GetName() : nullptr;
			return core::PlayerName(ShownName(a_player), core::SanitizeName(b ? b : ""), Sources::PlayerNameFromBase());
		}

		std::string VoiceTypeName(RE::BGSVoiceType* a_voice)
		{
			if (!a_voice) return {};
			if (const char* edid = a_voice->GetFormEditorID(); edid && *edid) return edid;
			const auto file = a_voice->GetFile(0);
			if (!file) return {};
			const std::string name(file->GetFilename());
			const std::uint32_t local = a_voice->GetLocalFormID();
			for (const auto& row : kVanillaVoices) {
				if (row.local == local && _stricmp(row.file, name.c_str()) == 0) return row.edid;
			}
			return {};
		}

		bool TextEntryOpen()
		{
			// Every text field that takes the keyboard (the console, SkyUI and UIExtensions text boxes, other mods'
			// boxes) calls ControlMap::AllowTextInput(true), which counts here.
			auto cm = RE::ControlMap::GetSingleton();
			return cm && cm->GetRuntimeData().textEntryCount > 0;
		}

		void GiveOrTake(const std::uint32_t (&a_ids)[4], bool a_give, RE::PlayerCharacter* a_player)
		{
			for (auto id : a_ids) {
				auto spell = Forms::Get<RE::SpellItem>(id);
				if (!spell) {
					logger::warn("{} 0x{:03X} not found: is {} enabled?", Forms::kPluginName, id, Forms::kPluginName);
					return;
				}
				const bool has = a_player->HasSpell(spell);
				if (a_give && !has) {
					a_player->AddSpell(spell);
				} else if (!a_give && has) {
					a_player->RemoveSpell(spell);
				}
			}
		}

		std::wstring Wide(const std::string& a_utf8)
		{
			if (a_utf8.empty()) return {};
			const int n = MultiByteToWideChar(CP_UTF8, 0, a_utf8.data(), static_cast<int>(a_utf8.size()), nullptr, 0);
			std::wstring w(static_cast<std::size_t>(n), L'\0');
			MultiByteToWideChar(CP_UTF8, 0, a_utf8.data(), static_cast<int>(a_utf8.size()), w.data(), n);
			return w;
		}

		RE::Setting* GameSetting(const char* a_name)
		{
			if (auto prefs = RE::INIPrefSettingCollection::GetSingleton()) {
				if (auto s = prefs->GetSetting(a_name)) return s;
			}
			auto ini = RE::INISettingCollection::GetSingleton();
			return ini ? ini->GetSetting(a_name) : nullptr;
		}

		// The game's own subtitle format: "<font color='#%.6X'>%s</font>: %s", the name in [Interface]
		// iSubtitleSpeakerNameColor, shown when bShowSubtitleSpeakerName is on.
		std::optional<std::uint32_t> SpeakerColor()
		{
			if (auto show = GameSetting("bShowSubtitleSpeakerName:Interface"); show && !show->GetBool()) return std::nullopt;
			if (auto c = GameSetting("iSubtitleSpeakerNameColor:Interface")) {
				switch (c->GetType()) {
				case RE::Setting::Type::kInteger:
					return static_cast<std::uint32_t>(c->GetInteger()) & 0xFFFFFF;
				case RE::Setting::Type::kUnsignedInteger:
					return c->GetUnsignedInteger() & 0xFFFFFF;
				default:
					break;
				}
			}
			return 0x999999;
		}

		// The subtitle field is HTML: the line's own < > & must show as text.
		std::string Html(const std::string& a_text)
		{
			std::string out;
			out.reserve(a_text.size());
			for (char c : a_text) {
				switch (c) {
				case '<': out += "&lt;"; break;
				case '>': out += "&gt;"; break;
				case '&': out += "&amp;"; break;
				default: out.push_back(c); break;
				}
			}
			return out;
		}

		// The HUD's subtitle field (hudmenu.swf), the one the game uses for its spoken lines; through the UI queue.
		void HudInvoke(const char* a_fn, std::optional<std::string> a_text)
		{
			SKSE::GetTaskInterface()->AddUITask([a_fn, text = std::move(a_text)] {
				auto ui = RE::UI::GetSingleton();
				auto hud = ui ? ui->GetMenu<RE::HUDMenu>() : nullptr;
				if (!hud || !hud->uiMovie) return;
				if (text) {
					const std::wstring w = Wide(*text);
					RE::GFxValue arg(w.c_str());
					hud->uiMovie->Invoke(a_fn, nullptr, &arg, 1);
				} else {
					hud->uiMovie->Invoke(a_fn, nullptr, nullptr, 0);
				}
			});
		}
	}

	RE::Actor* SkyrimAdapter::ActorOf(ActorId a_id) { return a_id == kNoActor ? nullptr : RE::TESForm::LookupByID<RE::Actor>(a_id); }

	void SkyrimAdapter::Install()
	{
		Voices::CleanOldFiles();
		SKSE::GetPapyrusInterface()->Register(RegisterPapyrus);
		Hooks::SetInputFilter([this](RE::InputEvent* a_head) { return FilterInput(a_head); });
		Sources::Install(
			[this](const WorldEvent& e) {
				for (auto& f : _world) f(e);
			},
			[this](const VanillaLine& l) {
				for (auto& f : _lines) f(l);
			},
			[this](const ModEvent& m) {
				for (auto& f : _mods) f(m);
			});
	}

	void SkyrimAdapter::Tick()
	{
		LipSync::Tick(_clock.Now());
		Sources::Tick();
	}

	// ---- characters ----

	ActorId SkyrimAdapter::Host()
	{
		auto p = RE::PlayerCharacter::GetSingleton();
		return p ? p->GetFormID() : kNoActor;
	}

	bool SkyrimAdapter::HostReady()
	{
		auto p = RE::PlayerCharacter::GetSingleton();
		return p && p->Is3DLoaded();
	}

	std::vector<ActorId> SkyrimAdapter::LoadedActors()
	{
		std::vector<ActorId> out;
		auto lists = RE::ProcessLists::GetSingleton();
		if (!lists) return out;
		for (auto& h : lists->highActorHandles) {
			auto ptr = h.get();
			if (auto a = ptr.get(); Usable(a) && !a->IsPlayerRef()) out.push_back(a->GetFormID());
		}
		return out;
	}

	std::vector<ActorId> SkyrimAdapter::Followers()
	{
		std::vector<ActorId> out;
		for (auto id : LoadedActors()) {
			auto a = ActorOf(id);
			if (a && a->IsPlayerTeammate() && !a->IsDead() && !a->IsCommandedActor()) out.push_back(id);
		}
		return out;
	}

	core::Facts SkyrimAdapter::FactsOf(ActorId a_id)
	{
		core::Facts f;
		auto a = ActorOf(a_id);
		if (!a) return f;
		auto player = RE::PlayerCharacter::GetSingleton();
		f.is_player = a == player;
		f.name = f.is_player ? PlayerName(player) : ShownName(a);
		if (f.name.empty()) return f;
		auto base = a->GetActorBase();
		f.gender = base && base->GetSex() == RE::SEX::kFemale ? "female" : "male";
		if (auto race = a->GetRace()) {
			if (const char* r = race->GetFullName(); r && *r) f.race = core::ToUtf8(r);
		}
		if (base) {
			f.voice_hint = VoiceTypeName(base->GetVoiceType());  // the voice type is the best hint the game has
		}
		if (f.is_player) {
			// No unique id for the player: every player character is the reference 0x14, so the profile matches the
			// player by name.
			return f;
		}
		f.unique_id = core::LocalFormId(a->GetFormID());
		if (base) {
			RE::TESNPC* tmpl = base;
			if (IsTemporary(base->GetFormID())) tmpl = a->GetTemplateBase();
			if (tmpl && !IsTemporary(tmpl->GetFormID())) f.template_id = core::LocalFormId(tmpl->GetFormID());
		}
		if (a->IsPlayerTeammate()) f.flags.push_back("follower");
		if (a->IsEssential()) f.flags.push_back("essential");
		if (a->IsChild()) f.flags.push_back("child");
		if (player && a->IsHostileToActor(player)) f.flags.push_back("hostile");
		if (a->IsDead()) f.flags.push_back("dead");
		f.distance_m = DistanceM(Host(), a_id);
		_known[f.name] = a->GetHandle();
		_known[f.unique_id] = a->GetHandle();
		return f;
	}

	Equipment SkyrimAdapter::EquipmentOf(ActorId a_id)
	{
		Equipment e;
		auto a = ActorOf(a_id);
		if (!a) return e;
		auto nameOf = [](const RE::TESForm* a_form) -> std::string {
			if (!a_form) return {};
			const char* n = a_form->GetName();
			return n && *n ? core::ToUtf8(n) : std::string();
		};
		// One pass over the worn armor (a_noInit: an inventory never opened is not built just for this). Unnamed
		// pieces (a race's skin, hidden addons) are not told.
		using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
		auto rank = [](const RE::TESObjectARMO* a_armor) {
			constexpr Slot kOrder[] = { Slot::kBody, Slot::kHead, Slot::kHair, Slot::kHands, Slot::kForearms, Slot::kFeet,
				Slot::kCalves, Slot::kAmulet, Slot::kRing, Slot::kCirclet, Slot::kShield };
			for (int i = 0; i < static_cast<int>(std::size(kOrder)); ++i) {
				if (a_armor->HasPartOf(kOrder[i])) return i;
			}
			return static_cast<int>(std::size(kOrder));
		};
		std::vector<std::pair<int, std::string>> worn;
		const auto inv = a->GetInventory([](RE::TESBoundObject& a_object) { return a_object.IsArmor(); }, true);
		for (const auto& [item, data] : inv) {
			const auto& [count, entry] = data;
			if (count <= 0 || !entry || !entry->IsWorn()) continue;
			const auto armor = item->As<RE::TESObjectARMO>();
			if (auto n = nameOf(armor); !n.empty()) worn.emplace_back(rank(armor), std::move(n));
		}
		std::sort(worn.begin(), worn.end());
		for (auto& [r, n] : worn) {
			if (std::find(e.worn.begin(), e.worn.end(), n) == e.worn.end()) e.worn.push_back(std::move(n));
		}
		e.right = nameOf(a->GetEquippedObject(false));
		if (const auto left = a->GetEquippedObject(true); left && !left->IsArmor()) e.left = nameOf(left);  // a shield is worn
		return e;
	}

	ActorId SkyrimAdapter::Find(const std::string& a_who)
	{
		if (a_who.empty()) return kNoActor;
		// The player first: a switching mod that trades names between bodies (Fus Ro Swap) gives the player the name
		// an NPC was known by. The names cached before the switch may then belong to other bodies: dropped.
		if (auto player = RE::PlayerCharacter::GetSingleton()) {
			if (auto name = PlayerName(player); name != _playerName) {
				_playerName = std::move(name);
				_known.clear();
			}
			if (_playerName == a_who) return player->GetFormID();
		}
		if (auto it = _known.find(a_who); it != _known.end()) {
			if (auto a = it->second.get().get()) return a->GetFormID();
		}
		ActorId byName = kNoActor;
		for (auto id : LoadedActors()) {
			if (core::LocalFormId(id) == a_who) return id;
			if (byName == kNoActor && ShownName(ActorOf(id)) == a_who) byName = id;
		}
		return byName;
	}

	std::string SkyrimAdapter::NameOf(ActorId a_id) { return Sources::NameOf(ActorOf(a_id)); }

	bool SkyrimAdapter::IsDead(ActorId a_id)
	{
		auto a = ActorOf(a_id);
		return !a || a->IsDead();
	}

	bool SkyrimAdapter::IsDowned(ActorId a_id)
	{
		auto a = ActorOf(a_id);
		return a && a->AsActorState()->IsBleedingOut();
	}

	bool SkyrimAdapter::IsLoaded(ActorId a_id)
	{
		auto a = ActorOf(a_id);
		return a && a->Is3DLoaded();
	}

	bool SkyrimAdapter::CanTalk(ActorId a_id)
	{
		auto a = ActorOf(a_id);
		return a && !a->IsDead() && !ShownName(a).empty();
	}

	double SkyrimAdapter::DistanceM(ActorId a_a, ActorId a_b)
	{
		auto a = ActorOf(a_a);
		auto b = ActorOf(a_b);
		if (!a || !b) return -1;
		return a->GetPosition().GetDistance(b->GetPosition()) * kMetersPerUnit;
	}

	std::optional<core::Vec3> SkyrimAdapter::HeadPosition(ActorId a_id)
	{
		auto a = ActorOf(a_id);
		if (!a || !a->Is3DLoaded()) return std::nullopt;
		const auto p = a->GetLookingAtLocation();
		return core::Vec3{ p.x * kMetersPerUnit, p.y * kMetersPerUnit, p.z * kMetersPerUnit };
	}

	double SkyrimAdapter::Facing(ActorId a_id)
	{
		auto a = ActorOf(a_id);
		return a ? a->GetAngleZ() : 0.0;
	}

	// The camera frame faces the horizontal line from the camera to the player character: no knowledge of the
	// camera node's axes is needed, and the frame cannot come out mirrored. In first person the body turns with
	// the view.
	std::optional<double> SkyrimAdapter::CameraHeading()
	{
		auto p = RE::PlayerCharacter::GetSingleton();
		auto pc = RE::PlayerCamera::GetSingleton();
		if (!p || !pc) return std::nullopt;
		if (pc->IsInFirstPerson()) return p->GetAngleZ();
		auto cam = RE::Main::WorldRootCamera();
		if (!cam) return std::nullopt;
		const RE::NiPoint3 head = p->GetLookingAtLocation();
		const RE::NiPoint3 c = cam->world.translate;
		const double dx = head.x - c.x, dy = head.y - c.y;
		if (dx * dx + dy * dy < 15.0 * 15.0) return p->GetAngleZ();  // camera right above the head
		return std::atan2(dx, dy);
	}

	Surroundings SkyrimAdapter::PlayerSurroundings()
	{
		Surroundings s;
		auto player = RE::PlayerCharacter::GetSingleton();
		if (!player) return s;
		// The place: an interior's cell name, then the location and its parent, two names at most ("Dragonsreach,
		// Whiterun", "Whiterun, Whiterun Hold"); in the wilds without a location, the worldspace ("Skyrim").
		std::vector<std::string> names;
		auto add = [&](RE::TESForm* a_form) {
			const char* n = a_form ? a_form->GetName() : nullptr;
			if (!n || !*n) return;
			auto u = core::ToUtf8(n);
			if (std::ranges::find(names, u) == names.end()) names.push_back(std::move(u));
		};
		const auto cell = player->GetParentCell();
		const bool interior = cell && cell->IsInteriorCell();
		if (interior) add(cell);
		int depth = 0;  // guards against a cycle of parent locations in a broken plugin
		for (auto loc = player->GetCurrentLocation(); loc && names.size() < 2 && depth < 8; loc = loc->parentLoc, ++depth) add(loc);
		if (names.empty()) add(player->GetWorldspace());
		for (const auto& n : names) s.place += (s.place.empty() ? "" : ", ") + n;

		if (auto calendar = RE::Calendar::GetSingleton()) s.hour = calendar->GetHour();

		// The weather outdoors only: an interior has no sky (Skyrim keeps the last outdoor weather).
		if (auto sky = RE::Sky::GetSingleton(); !interior && sky && sky->currentWeather) {
			const auto& flags = sky->currentWeather->data.flags;
			using F = RE::TESWeather::WeatherDataFlag;
			if (flags.any(F::kSnow)) s.sky = core::texts::Sky::kSnow;
			else if (flags.any(F::kRainy)) s.sky = core::texts::Sky::kRain;
			else if (flags.any(F::kCloudy)) s.sky = core::texts::Sky::kCloudy;
			else if (flags.any(F::kPleasant)) s.sky = core::texts::Sky::kClear;
		}
		return s;
	}

	std::string SkyrimAdapter::PlayerSignature()
	{
		auto p = RE::PlayerCharacter::GetSingleton();
		if (!p) return {};
		// The base FormID is left out: both switching mods keep the player's base (00000007) and change its name,
		// sex and race.
		auto b = p->GetActorBase();
		auto r = p->GetRace();
		const int sex = b ? static_cast<int>(b->GetSex()) : -1;
		return std::format("{}|{}|{:08X}", PlayerName(p), sex, r ? r->GetFormID() : 0);
	}

	void SkyrimAdapter::SetPlayerNameFromBase(bool a_on) { Sources::SetPlayerNameFromBase(a_on); }

	// ---- player input and UI ----

	ActorId SkyrimAdapter::Target(bool a_dialogueFirst)
	{
		auto ui = RE::UI::GetSingleton();
		if (a_dialogueFirst && ui && ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME)) {
			if (auto mtm = RE::MenuTopicManager::GetSingleton()) {
				auto ref = mtm->speaker.get();
				if (auto a = ref ? ref->As<RE::Actor>() : nullptr; a && !a->IsPlayerRef()) return a->GetFormID();
			}
		}
		if (auto pick = RE::CrosshairPickData::GetSingleton()) {
			for (auto handle : { pick->targetActor, pick->GetActiveTarget() }) {
				auto ref = handle.get();
				if (auto a = ref ? ref->As<RE::Actor>() : nullptr; a && !a->IsPlayerRef()) return a->GetFormID();
			}
		}
		return kNoActor;
	}

	std::string SkyrimAdapter::InputBlocker()
	{
		auto ui = RE::UI::GetSingleton();
		auto player = RE::PlayerCharacter::GetSingleton();
		if (!ui || !player || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) || !player->Is3DLoaded()) return "loading";
		if (ui->IsMenuOpen(RE::MainMenu::MENU_NAME)) return "main menu";
		if (player->IsDead()) return "death screen";
		if (TextEntryOpen()) return "text input";
		if (ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME)) return "vanilla dialogue";
		if (MenuPaused() || ui->IsMenuOpen(RE::Console::MENU_NAME) || ui->IsMenuOpen(RE::FavoritesMenu::MENU_NAME)) return "menu";
		// Scenes and cutscenes take the controls away; ULANA's own block_keys does not (it holds events).
		if (auto cm = RE::ControlMap::GetSingleton(); cm && !cm->IsMovementControlsEnabled() && !_blocked) return "cutscene";
		return {};
	}

	bool SkyrimAdapter::HotkeysAllowed()
	{
		if (_blocked) return false;  // the player is typing in ULANA
		auto ui = RE::UI::GetSingleton();
		auto player = RE::PlayerCharacter::GetSingleton();
		if (!ui || !player || !player->Is3DLoaded()) return false;
		if (ui->IsMenuOpen(RE::Console::MENU_NAME) || ui->IsMenuOpen(RE::MainMenu::MENU_NAME) ||
			ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) || TextEntryOpen()) {
			return false;
		}
		// Add works in vanilla dialogue (adds the NPC in dialogue); not in the other menus that pause.
		return !MenuPaused() || ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME);
	}

	bool SkyrimAdapter::IsPaused()
	{
		auto ui = RE::UI::GetSingleton();
		return ui && ui->GameIsPaused();
	}

	bool SkyrimAdapter::MenuPaused()
	{
		auto ui = RE::UI::GetSingleton();
		return ui && ui->numPausesGame > (_frozen ? 1u : 0u);
	}

	// ULANA's pause holds one of the UI's game pauses, as a menu with the "pauses game" flag does while open.
	void SkyrimAdapter::Freeze(bool a_on)
	{
		auto ui = RE::UI::GetSingleton();
		if (!ui || a_on == _frozen) return;
		if (a_on) {
			++ui->numPausesGame;
		} else if (ui->numPausesGame > 0) {
			--ui->numPausesGame;
		}
		_frozen = a_on;
		Voices::Hold(a_on);
	}

	bool SkyrimAdapter::IsQuitting()
	{
		auto main = RE::Main::GetSingleton();
		return main && main->GetRuntimeData().quitGame;
	}

	void SkyrimAdapter::Notify(const std::string& a_text)
	{
		if (!a_text.empty()) RE::SendHUDMessage::ShowHUDMessage(a_text.c_str(), nullptr, false);
	}

	void SkyrimAdapter::ShowMessageBox(const std::string& a_text) { RE::DebugMessageBox(a_text.c_str()); }

	bool SkyrimAdapter::GiveEntryPoints(bool a_spells, bool a_powers)
	{
		auto player = RE::PlayerCharacter::GetSingleton();
		if (!player || !player->Is3DLoaded()) return false;
		GiveOrTake(Forms::kSpells, a_spells, player);
		GiveOrTake(Forms::kPowers, a_powers, player);
		return true;
	}

	void SkyrimAdapter::BlockKeys(bool a_on, const std::set<std::uint32_t>& a_except)
	{
		_blocked = a_on;
		_allowedKeys = a_on ? a_except : std::set<std::uint32_t>{};
	}

	bool SkyrimAdapter::ExclusiveFullscreen()
	{
		if (auto w = RE::BSGraphics::Renderer::GetCurrentRenderWindow(); w && w->swapChain) {
			REX::W32::BOOL fs = 0;
			if (w->swapChain->GetFullscreenState(&fs, nullptr) == 0) return fs != 0;
		}
		// No swap chain yet: SkyrimPrefs.ini [Display] bFull Screen
		if (auto ini = RE::INIPrefSettingCollection::GetSingleton()) {
			if (auto s = ini->GetSetting("bFull Screen:Display")) return s->GetBool();
		}
		return false;
	}

	RE::InputEvent* SkyrimAdapter::FilterInput(RE::InputEvent* a_head)
	{
		std::vector<core::KeyChord> pressed;
		RE::InputEvent* head = nullptr;
		RE::InputEvent** tail = &head;
		for (auto e = a_head; e;) {
			auto next = e->next;
			bool keep = true;
			if (e->GetEventType() == RE::INPUT_EVENT_TYPE::kButton && e->GetDevice() == RE::INPUT_DEVICE::kKeyboard) {
				auto b = e->AsButtonEvent();
				const std::uint32_t code = b->GetIDCode();
				if (b->IsDown()) {
					// The real modifier state (a release lost during alt-tab must not leave Shift stuck).
					const auto held = [](int a_vk) { return (GetAsyncKeyState(a_vk) & 0x8000) != 0; };
					pressed.push_back(core::PressedChord(code, { .shift = held(VK_SHIFT), .leftCtrl = held(VK_LCONTROL),
						.rightCtrl = held(VK_RCONTROL), .leftAlt = held(VK_LMENU), .rightAlt = held(VK_RMENU) }));
				}
				// While blocked, keys do not reach the game except the allowed ones; releases always do (a key held
				// when the block started must not stay down).
				if (_blocked && b->IsPressed() && !_allowedKeys.contains(code)) keep = false;
			} else if (_blocked && e->GetEventType() == RE::INPUT_EVENT_TYPE::kChar) {
				keep = false;
			}
			if (keep) {
				*tail = e;
				tail = &e->next;
			}
			e = next;
		}
		*tail = nullptr;
		for (const auto& chord : pressed) {
			for (auto& f : _keys) f(chord);
		}
		return head;
	}

	// ---- subscriptions, actions ----

	void SkyrimAdapter::SubscribeCommands(std::function<void(Command, ActorId)> a_fn) { g_command = std::move(a_fn); }

	void SkyrimAdapter::PerformAction(const std::string& a_action, ActorId a_actor, std::function<void(bool, const std::string&)> a_done)
	{
		Actions::Perform(a_action, ActorOf(a_actor), std::move(a_done));
	}

	// ---- speech ----

	VoiceId SkyrimAdapter::PlayVoice(ActorId a_speaker, const std::string& a_clipUtf8, std::string& a_why)
	{
		return Voices::Play(ActorOf(a_speaker), a_clipUtf8, a_why);
	}

	bool SkyrimAdapter::VoicePlaying(VoiceId a_voice) { return Voices::Playing(a_voice); }
	void SkyrimAdapter::ReleaseVoice(VoiceId a_voice) { Voices::Release(a_voice); }
	bool SkyrimAdapter::InGameDialogue(ActorId a_actor) { return Voices::InGameDialogue(ActorOf(a_actor)); }

	void SkyrimAdapter::MouthPhonemes(ActorId a_actor, std::shared_ptr<const core::lip::Track> a_track, core::GameClock::time_point a_start)
	{
		LipSync::Play(ActorOf(a_actor), std::move(a_track), a_start);
	}

	void SkyrimAdapter::MouthEnvelope(ActorId a_actor, std::vector<float> a_values, double a_rateHz, core::GameClock::time_point a_start)
	{
		LipSync::Play(ActorOf(a_actor), std::move(a_values), a_rateHz, a_start);
	}

	void SkyrimAdapter::MouthStop(ActorId a_actor)
	{
		if (auto a = ActorOf(a_actor)) LipSync::Stop(a);
	}

	void SkyrimAdapter::KeepQuiet(const std::vector<ActorId>& a_participants, const std::set<ActorId>& a_saying)
	{
		std::vector<RE::Actor*> participants, saying;
		for (auto id : a_participants) {
			if (auto a = ActorOf(id)) participants.push_back(a);
		}
		for (auto id : a_saying) {
			if (auto a = ActorOf(id)) saying.push_back(a);
		}
		Voices::KeepQuiet(participants, saying);
	}

	// ---- subtitles ----

	void SkyrimAdapter::ShowSubtitle(const std::string& a_speaker, const std::string& a_text)
	{
		const auto color = a_speaker.empty() ? std::nullopt : SpeakerColor();
		HudInvoke("_root.HUDMovieBaseInstance.ShowSubtitle",
			color ? std::format("<font color='#{:06X}'>{}</font>: {}", *color, Html(a_speaker), Html(a_text)) : Html(a_text));
	}

	void SkyrimAdapter::HideSubtitle() { HudInvoke("_root.HUDMovieBaseInstance.HideSubtitle", std::nullopt); }
}
