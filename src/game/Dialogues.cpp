// SPDX-License-Identifier: MIT
#include "game/Dialogues.h"

#include "game/Forms.h"
#include "game/SkyrimAdapter.h"

namespace game
{
	namespace
	{
		void Membership(RE::Actor* a_actor, RE::TESFaction* a_faction, bool a_in)
		{
			if (!a_actor) return;
			const bool in = a_actor->IsInFaction(a_faction);
			if (a_in && !in) {
				a_actor->AddToFaction(a_faction, 0);
			} else if (!a_in && in) {
				a_actor->RemoveFromFaction(a_faction);
			}
		}
	}

	void Dialogues::Install(features::Context& a_ctx)
	{
		Feature::Install(a_ctx);
		Settings().OnChanged([this](const std::vector<std::string>& a_changed) {
			if (std::find(a_changed.begin(), a_changed.end(), core::manifest::id::kAddDialogues) != a_changed.end()) Apply();
		});
	}

	void Dialogues::Apply()
	{
		if (auto g = Forms::Get<RE::TESGlobal>(Forms::kAddDialoguesGlobal)) {
			g->value = Settings().Bool(core::manifest::id::kAddDialogues) ? 1.0f : 0.0f;
		} else {
			logger::warn("{} 0x{:03X} (ULANAAddDialogues) not found", Forms::kPluginName, Forms::kAddDialoguesGlobal);
		}
	}

	void Dialogues::Tick(core::GameClock::time_point a_now)
	{
		if (a_now < _next) return;
		_next = a_now + std::chrono::seconds(1);
		auto faction = Forms::Get<RE::TESFaction>(Forms::kParticipantFaction);
		auto player = RE::PlayerCharacter::GetSingleton();
		auto lists = RE::ProcessLists::GetSingleton();
		if (!faction || !player || !player->Is3DLoaded() || !lists) return;
		std::set<RE::Actor*> participants;
		if (Roster().Running()) {
			for (const auto& who : Roster().All()) {
				if (auto a = SkyrimAdapter::ActorOf(Game().Find(who))) participants.insert(a);
			}
		}
		Membership(player, faction, Roster().Running());
		lists->ForEachHighActor([&](RE::Actor* a) {
			Membership(a, faction, participants.contains(a));
			return RE::BSContainer::ForEachResult::kContinue;
		});
	}
}
