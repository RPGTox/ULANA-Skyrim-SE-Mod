// SPDX-License-Identifier: MIT
#include "game/Voices.h"

#include <Windows.h>

#include <filesystem>

#include "game/Forms.h"

namespace fs = std::filesystem;

namespace game::Voices
{
	namespace
	{
		// ULANA.esp's sound descriptor for the voices (ULANAVoice: Voice category, 3D dialogue output model, as the
		// game's own voices have). For each line the clip is written over one of 8 slot files
		// (Data\Sound\ULANA\voice_0..7.wav), the descriptor is pointed at it and played. The slots ship with the
		// mod: the engine only finds loose files whose names exist when the game starts (a new name per line never
		// played). Sounds made straight from a file (GetSoundHandleByFile) never played either.
		constexpr std::uint32_t kVoiceSlots = 8;
		std::uint32_t g_nextSlot = 0;
		std::uint64_t g_nextId = 1;
		std::unordered_map<std::uint64_t, RE::BSSoundHandle> g_voices;

		fs::path GameDir()
		{
			std::wstring buf(MAX_PATH, L'\0');
			for (;;) {
				const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
				if (n == 0) return fs::current_path();
				if (n < buf.size()) {
					buf.resize(n);
					return fs::path(buf).parent_path();
				}
				buf.resize(buf.size() * 2);
			}
		}

		std::string Utf8(const fs::path& a_p)
		{
			const auto u = a_p.u8string();
			return std::string(u.begin(), u.end());
		}

		fs::path FromUtf8(const std::string& a_s) { return fs::path(std::u8string(a_s.begin(), a_s.end())); }

		// The engine's form of a descriptor's file path: the ID it made from ULANAVoice's file
		// ("Data\Sound\ULANA\voice.wav") tells whether "Data\" is kept in it.
		const char* PathPrefix(const RE::BGSStandardSoundDef* a_def)
		{
			static const char* prefix = [&]() -> const char* {
				if (!a_def || a_def->soundFiles.empty()) return "Data\\";
				const auto& loaded = a_def->soundFiles[0];
				for (const char* p : { "Data\\", "" }) {
					RE::BSResource::ID id;
					id.GenerateFromPath((std::string(p) + "Sound\\ULANA\\voice.wav").c_str());
					if (id.file == loaded.file && id.dir == loaded.dir) {
						logger::info("voices: sound paths {}", *p ? "with Data\\" : "without Data\\");
						return p;
					}
				}
				logger::info("voices: the engine's sound path form is unknown (tried with and without Data\\)");
				return "Data\\";
			}();
			return prefix;
		}

		// Where the voice comes from: the speaker's head (its root without one).
		RE::NiAVObject* VoiceNode(RE::Actor* a_actor)
		{
			auto root = a_actor ? a_actor->Get3D() : nullptr;
			if (!root) return nullptr;
			if (auto head = root->GetObjectByName("NPC Head [Head]")) return head;
			return root;
		}

		// ---- the game's own voices ----
		// ULANA's lines are no dialogue: the engine thinks the speaker silent and goes on with its own lines. The
		// order: the player's vanilla dialogue and the quests first, then ULANA's line, then background chatter.
		enum class Vanilla
		{
			kNone,        // no vanilla voice now
			kBackground,  // chatter: cut during a conversation
			kCombat,      // a combat bark: cut during a ULANA line
			kPriority,    // a quest / dialogue / scene line: ULANA's line gives way
			kOther,       // left alone (crime reactions, shouts, breathing, unknown)
		};

		Vanilla Classify(RE::TESTopic* a_topic)
		{
			using S = RE::DIALOGUE_DATA::Subtype;
			if (!a_topic) return Vanilla::kOther;
			switch (a_topic->data.subtype.get()) {
			case S::kHello:
			case S::kIdle:
			case S::kAlertIdle:
			case S::kLostIdle:
			case S::kNormalToAlert:
			case S::kAlertToNormal:
			case S::kLostToNormal:
			case S::kObserveCombat:
			case S::kNoticeCorpse:
			case S::kTimeToGo:
			case S::kGoodBye:
			case S::kSwingMeleeWeapon:
			case S::kShootBow:
			case S::kZKeyObject:
			case S::kJump:
			case S::kKnockOverObject:
			case S::kDestroyObject:
			case S::kStandonFurniture:
			case S::kLockedObject:
			case S::kPursueIdleTopic:
			case S::kPlayerCastProjectileSpell:
			case S::kPlayerCastSelfSpell:
			case S::kPlayerShout:
			case S::kActorCollidewithActor:
			case S::kPlayerinIronSights:
				return Vanilla::kBackground;
			case S::kAttack:
			case S::kPowerAttack:
			case S::kBash:
			case S::kHit:
			case S::kFlee:
			case S::kBleedout:
			case S::kAvoidThreat:
			case S::kDeath:
			case S::kGroupStrategy:
			case S::kBlock:
			case S::kTaunt:
			case S::kAllyKilled:
			case S::kYield:
			case S::kAcceptYield:
			case S::kAlertToCombat:
			case S::kNormalToCombat:
			case S::kCombatToNormal:
			case S::kCombatToLost:
			case S::kLostToCombat:
			case S::kDetectFriendDie:
			case S::kCombatGrunt:
				return Vanilla::kCombat;
			case S::kCustom:  // script and quest lines (Say), scenes' lines
			case S::kForceGreet:
			case S::kRumors:
			case S::kUnk3:
			case S::kIntimidate:
			case S::kFlatter:
			case S::kBribe:
			case S::kAskGift:
			case S::kGift:
			case S::kAskFavor:
			case S::kFavor:
			case S::kShowRelationships:
			case S::kFollow:
			case S::kReject:
			case S::kScene:
			case S::kShow:
			case S::kAgree:
			case S::kRefuse:
			case S::kExitFavorState:
			case S::kMoralRefusal:
			case S::kServiceRefusal:
			case S::kRepair:
			case S::kTravel:
			case S::kTraining:
			case S::kBarterExit:
			case S::kRepairExit:
			case S::kRecharge:
			case S::kRechargeExit:
			case S::kTrainingExit:
			case S::kSharedInfo:
				return Vanilla::kPriority;
			default:
				return Vanilla::kOther;
			}
		}

		RE::BSSoundHandle* VoiceHandles(RE::Actor* a_actor)
		{
			auto proc = a_actor ? a_actor->GetActorRuntimeData().currentProcess : nullptr;
			auto high = proc ? proc->high : nullptr;
			return high ? high->soundHandles : nullptr;
		}

		// The vanilla line a_actor says now (ULANA's sound is never among the actor's own voice sounds).
		Vanilla VanillaVoice(RE::Actor* a_actor, RE::TESTopic** a_topic = nullptr)
		{
			bool playing = false;
			if (auto h = VoiceHandles(a_actor)) {
				for (int i = 0; i < 2; ++i) playing = playing || (h[i].IsValid() && h[i].IsPlaying());
			}
			auto say = a_actor->extraList.GetByType<RE::ExtraSayToTopicInfo>();
			if (say && say->sound.IsValid() && say->sound.IsPlaying()) playing = true;
			if (!playing) return Vanilla::kNone;
			if (a_topic) *a_topic = say ? say->topic : nullptr;
			return Classify(say ? say->topic : nullptr);
		}

		bool InDialogueMenu(RE::Actor* a_actor)
		{
			auto menu = RE::MenuTopicManager::GetSingleton();
			if (!menu || !menu->menuOpen) return false;
			if (a_actor->IsPlayerRef()) return true;  // the player's ULANA line waits for the menu to close
			auto handle = a_actor->GetHandle();
			return menu->speaker == handle || menu->lastSpeaker == handle;
		}

		// The actor the player talks / just talked with: its hellos and goodbyes are the dialogue's own, even in the
		// frame before the dialogue menu counts as open.
		bool PlayersInterlocutor(RE::Actor* a_actor)
		{
			auto menu = RE::MenuTopicManager::GetSingleton();
			if (!menu) return false;
			auto handle = a_actor->GetHandle();
			return menu->speaker == handle || menu->lastSpeaker == handle;
		}

		void RemoveEngineSubtitles(RE::Actor* a_actor)
		{
			auto mgr = RE::SubtitleManager::GetSingleton();
			if (!mgr) return;
			RE::BSSpinLockGuard guard(mgr->lock);
			const auto self = a_actor->GetHandle();
			for (auto it = mgr->subtitles.begin(); it != mgr->subtitles.end();) {
				if (it->speaker == self) {
					it = mgr->subtitles.erase(it);
				} else {
					++it;
				}
			}
			if (mgr->currentSpeaker == self) mgr->currentSpeaker.reset();
		}

		void StopVanillaVoice(RE::Actor* a_actor)
		{
			if (auto h = VoiceHandles(a_actor)) {
				for (int i = 0; i < 2; ++i) {
					if (h[i].IsValid() && h[i].IsPlaying()) h[i].Stop();
				}
			}
			if (auto say = a_actor->extraList.GetByType<RE::ExtraSayToTopicInfo>(); say && say->sound.IsValid()) {
				say->sound.Stop();
			}
			RemoveEngineSubtitles(a_actor);  // its subtitle goes with it
		}
	}

	std::uint64_t Play(RE::Actor* a_actor, const std::string& a_clipUtf8, std::string& a_why)
	{
		auto mgr = RE::BSAudioManager::GetSingleton();
		auto form = Forms::Get<RE::BGSSoundDescriptorForm>(Forms::kVoiceSound);
		auto def = form ? skyrim_cast<RE::BGSStandardSoundDef*>(form->soundDescriptor) : nullptr;
		if (!mgr || !def || def->soundFiles.empty()) {
			a_why = "ULANA.esp's ULANAVoice is missing (is ULANA.esp enabled and up to date?)";
			return 0;
		}
		const std::string soundPath = std::format("Sound\\ULANA\\voice_{}.wav", g_nextSlot++ % kVoiceSlots);
		const fs::path file = GameDir() / "Data" / FromUtf8(soundPath);
		std::error_code ec;
		fs::create_directories(file.parent_path(), ec);
		fs::remove(file, ec);  // the old file goes, the new one comes (as the game's voice files)
		ec.clear();
		fs::copy_file(FromUtf8(a_clipUtf8), file, fs::copy_options::overwrite_existing, ec);
		if (ec) {
			a_why = std::format("{} not written: {}", Utf8(file), ec.message());
			return 0;
		}
		const std::string path = PathPrefix(def) + soundPath;
		RE::BSResource::ID id;
		id.GenerateFromPath(path.c_str());
		def->soundFiles[0] = id;
		RE::BSSoundHandle handle;
		if (!mgr->GetSoundHandle(handle, form) || !handle.IsValid()) {
			a_why = "the game gave no sound for " + path;
			return 0;
		}
		if (auto node = VoiceNode(a_actor)) handle.SetObjectToFollow(node);
		if (!handle.Play()) {
			handle.FadeOutAndRelease(0);
			a_why = "the game did not play " + path;
			return 0;
		}
		const auto voice = g_nextId++;
		g_voices[voice] = handle;
		logger::debug("voice {}: {}", voice, soundPath);
		return voice;
	}

	bool Playing(std::uint64_t a_voice)
	{
		auto it = g_voices.find(a_voice);
		return it != g_voices.end() && it->second.IsValid() && it->second.IsPlaying();
	}

	// The sound goes back to the engine: a sound left to itself (stopped, still attached to its speaker) stays
	// allocated, and other voices then stop playing. The slot file stays: its name must exist for the next lines.
	void Release(std::uint64_t a_voice)
	{
		auto it = g_voices.find(a_voice);
		if (it == g_voices.end()) return;
		if (it->second.IsValid()) it->second.FadeOutAndRelease(0);
		g_voices.erase(it);
	}

	void ReleaseAll()
	{
		for (auto& [id, h] : g_voices) {
			if (h.IsValid()) h.FadeOutAndRelease(0);
		}
		g_voices.clear();
	}

	namespace
	{
		std::vector<RE::BSSoundHandle> g_paused;  // the voices Hold(true) paused, resumed by Hold(false)

		void HoldOne(RE::BSSoundHandle& a_h)
		{
			if (a_h.IsValid() && a_h.IsPlaying() && a_h.Pause()) g_paused.push_back(a_h);
		}
	}

	// ULANA's pause stops the game's time, not its sounds (a menu that pauses the game does both): the voices are
	// paused here, ULANA's and the loaded actors' own lines, and resumed where they stopped.
	void Hold(bool a_on)
	{
		if (!a_on) {
			for (auto& h : g_paused) {
				if (h.IsValid()) h.Play();
			}
			logger::debug("voices: {} resumed", g_paused.size());
			g_paused.clear();
			return;
		}
		if (!g_paused.empty()) return;
		for (auto& [id, h] : g_voices) HoldOne(h);
		auto hold = [](RE::Actor* a) {
			if (auto h = VoiceHandles(a)) {
				for (int i = 0; i < 2; ++i) HoldOne(h[i]);
			}
			if (auto say = a->extraList.GetByType<RE::ExtraSayToTopicInfo>(); say) HoldOne(say->sound);
		};
		if (auto player = RE::PlayerCharacter::GetSingleton()) hold(player);
		if (auto lists = RE::ProcessLists::GetSingleton()) {
			lists->ForEachHighActor([&](RE::Actor* a) {
				hold(a);
				return RE::BSContainer::ForEachResult::kContinue;
			});
		}
		logger::debug("voices: {} paused", g_paused.size());
	}

	bool InGameDialogue(RE::Actor* a_actor)
	{
		if (!a_actor) return false;
		if (InDialogueMenu(a_actor)) return true;
		return !a_actor->IsPlayerRef() && VanillaVoice(a_actor) == Vanilla::kPriority;
	}

	bool DialogueLine(RE::Actor* a_actor, RE::TESTopic* a_topic)
	{
		if (!a_actor) return false;
		const auto kind = Classify(a_topic);
		if (kind == Vanilla::kPriority) return true;
		// In the dialogue menu the NPC's hellos and goodbyes belong to the talk (not its combat barks).
		return kind != Vanilla::kCombat && PlayersInterlocutor(a_actor) && InDialogueMenu(a_actor);
	}

	void KeepQuiet(const std::vector<RE::Actor*>& a_participants, const std::vector<RE::Actor*>& a_saying)
	{
		std::set<RE::Actor*> seen;
		auto consider = [&](RE::Actor* a_actor) {
			if (!a_actor || a_actor->IsPlayerRef() || !a_actor->Is3DLoaded() || !seen.insert(a_actor).second) return;
			const bool ulana = std::find(a_saying.begin(), a_saying.end(), a_actor) != a_saying.end();
			if (ulana) RemoveEngineSubtitles(a_actor);  // they would cover ULANA's line in the same field
			// The player's dialogue, a scene: never touched.
			if (InDialogueMenu(a_actor) || a_actor->GetCurrentScene() != nullptr) return;
			RE::TESTopic* topic = nullptr;
			const auto kind = VanillaVoice(a_actor, &topic);
			if (kind == Vanilla::kBackground && topic && PlayersInterlocutor(a_actor)) {
				using S = RE::DIALOGUE_DATA::Subtype;
				const auto sub = topic->data.subtype.get();
				if (sub == S::kHello || sub == S::kGoodBye) return;  // the dialogue's greeting / farewell
			}
			if (kind == Vanilla::kBackground || (kind == Vanilla::kCombat && ulana)) {
				logger::debug("{:08X}: vanilla line cut ({}, topic {:08X})", a_actor->GetFormID(),
					kind == Vanilla::kBackground ? "background" : "combat bark", topic ? topic->GetFormID() : 0);
				StopVanillaVoice(a_actor);
			}
		};
		for (auto a : a_participants) consider(a);
		for (auto a : a_saying) consider(a);  // a speaker after the conversation's end
	}

	void CleanOldFiles()
	{
		std::error_code ec;
		const auto root = GameDir() / "Data" / "Sound" / "Voice" / Forms::kPluginName;
		if (fs::is_directory(root, ec)) {
			for (const auto& dir : fs::directory_iterator(root, ec)) {
				if (!dir.is_directory(ec)) continue;
				for (const auto& f : fs::directory_iterator(dir.path(), ec)) {
					if (f.path().filename().string().rfind("ULANASpeak_", 0) == 0) fs::remove(f.path(), ec);
				}
			}
		}
		fs::remove_all(fs::temp_directory_path(ec) / "ULANA-SkyrimSE", ec);
	}
}
