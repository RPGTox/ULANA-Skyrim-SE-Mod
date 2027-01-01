#pragma once
// SPDX-License-Identifier: MIT
//
// GameAdapter for Skyrim SE / AE. An actor id is its FormID. Main thread.

#include "game/GameAdapter.h"

namespace game
{
	class SkyrimAdapter final : public GameAdapter
	{
	public:
		explicit SkyrimAdapter(const core::GameClock& a_clock) : _clock(a_clock) {}

		// After data load: event sinks, input filter, Papyrus natives.
		void Install();
		// Per frame, after the features: the faces, the retried vanilla lines.
		void Tick();

		static RE::Actor* ActorOf(ActorId a_id);

		ActorId Host() override;
		bool HostReady() override;
		std::vector<ActorId> Followers() override;
		std::vector<ActorId> LoadedActors() override;
		core::Facts FactsOf(ActorId a_actor) override;
		Equipment EquipmentOf(ActorId a_actor) override;
		ActorId Find(const std::string& a_who) override;
		std::string NameOf(ActorId a_actor) override;
		bool IsDead(ActorId a_actor) override;
		bool IsDowned(ActorId a_actor) override;
		bool IsLoaded(ActorId a_actor) override;
		bool CanTalk(ActorId a_actor) override;
		double DistanceM(ActorId a_a, ActorId a_b) override;
		std::optional<core::Vec3> HeadPosition(ActorId a_actor) override;
		double Facing(ActorId a_actor) override;
		std::optional<double> CameraHeading() override;
		std::string PlayerSignature() override;
		void SetPlayerNameFromBase(bool a_on) override;
		void ForgetActors() override { _known.clear(); }
		Surroundings PlayerSurroundings() override;

		ActorId Target(bool a_dialogueFirst) override;
		std::string InputBlocker() override;
		bool HotkeysAllowed() override;
		bool IsPaused() override;
		bool IsQuitting() override;
		void Notify(const std::string& a_text) override;
		void ShowMessageBox(const std::string& a_text) override;
		bool GiveEntryPoints(bool a_spells, bool a_powers) override;
		void BlockKeys(bool a_on, const std::set<std::uint32_t>& a_except) override;
		bool KeysBlocked() override { return _blocked; }
		void Freeze(bool a_on) override;
		bool ExclusiveFullscreen() override;

		void SubscribeKeys(std::function<void(const core::KeyChord&)> a_fn) override { _keys.push_back(std::move(a_fn)); }
		void SubscribeCommands(std::function<void(Command, ActorId)> a_fn) override;
		void SubscribeWorld(std::function<void(const WorldEvent&)> a_fn) override { _world.push_back(std::move(a_fn)); }
		void SubscribeVanillaLines(std::function<void(const VanillaLine&)> a_fn) override { _lines.push_back(std::move(a_fn)); }
		void SubscribeModEvents(std::function<void(const ModEvent&)> a_fn) override { _mods.push_back(std::move(a_fn)); }

		void PerformAction(const std::string& a_action, ActorId a_actor, std::function<void(bool, const std::string&)> a_done) override;

		VoiceId PlayVoice(ActorId a_speaker, const std::string& a_clipUtf8, std::string& a_why) override;
		bool VoicePlaying(VoiceId a_voice) override;
		void ReleaseVoice(VoiceId a_voice) override;
		bool InGameDialogue(ActorId a_actor) override;
		void MouthPhonemes(ActorId a_actor, std::shared_ptr<const core::lip::Track> a_track, core::GameClock::time_point a_start) override;
		void MouthEnvelope(ActorId a_actor, std::vector<float> a_values, double a_rateHz, core::GameClock::time_point a_start) override;
		void MouthStop(ActorId a_actor) override;
		void KeepQuiet(const std::vector<ActorId>& a_participants, const std::set<ActorId>& a_sayingUlanaLine) override;

		void ShowSubtitle(const std::string& a_speaker, const std::string& a_text) override;
		void HideSubtitle() override;

	private:
		RE::InputEvent* FilterInput(RE::InputEvent* a_head);

		const core::GameClock& _clock;
		std::unordered_map<std::string, RE::ActorHandle> _known;  // address -> actor
		std::string _playerName;  // the player's name _known was filled under (Find)
		bool _blocked = false;
		bool _frozen = false;  // one of the UI's game pauses is ULANA's
		bool MenuPaused();     // a menu pauses the game (not ULANA's own pause)
		std::set<std::uint32_t> _allowedKeys;
		std::vector<std::function<void(const core::KeyChord&)>> _keys;
		std::vector<std::function<void(const WorldEvent&)>> _world;
		std::vector<std::function<void(const VanillaLine&)>> _lines;
		std::vector<std::function<void(const ModEvent&)>> _mods;
	};
}
