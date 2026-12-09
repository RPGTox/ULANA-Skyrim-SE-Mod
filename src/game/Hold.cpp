// SPDX-License-Identifier: MIT
#include "game/Hold.h"

#include "game/Forms.h"
#include "game/SkyrimAdapter.h"

namespace game
{
	namespace
	{
		constexpr std::size_t kSlots = 10;

		// A quest drives a_actor: a scene, or an alias of another running quest that gives it packages.
		bool QuestDriven(RE::Actor* a_actor, const RE::TESQuest* a_mine)
		{
			if (a_actor->GetCurrentScene()) return true;
			if (a_actor->IsPlayerTeammate()) return false;  // follower frameworks keep followers in aliases: expected
			auto aliases = a_actor->extraList.GetByType<RE::ExtraAliasInstanceArray>();
			if (!aliases) return false;
			RE::BSReadLockGuard guard(aliases->lock);
			for (auto* inst : aliases->aliases) {
				if (!inst || !inst->quest || inst->quest == a_mine || !inst->quest->IsRunning()) continue;
				if (inst->instancedPackages && !inst->instancedPackages->empty()) return true;
			}
			return false;
		}
	}

	void Hold::OnSessionStart()
	{
		_held.clear();
		_sync = true;
	}

	void Hold::Tick(core::GameClock::time_point a_now)
	{
		if (a_now < _next) return;
		_next = a_now + std::chrono::seconds(1);
		auto mine = Forms::Get<RE::TESQuest>(Forms::kHoldQuest);
		if (!mine) {
			if (_sync) {
				_sync = false;
				logger::warn("hold: ULANA.esp's ULANAHold is missing (is ULANA.esp up to date?)");
			}
			return;
		}
		if (!mine->IsRunning() && !mine->IsStarting()) mine->Start();  // a save made before it existed
		std::vector<RE::Actor*> wanted;
		if (Settings().Bool(core::manifest::id::kHoldParticipants) && Roster().Running()) {
			for (const auto& who : Roster().All()) {
				auto a = SkyrimAdapter::ActorOf(Game().Find(who));
				if (!a || a->IsPlayerRef() || a->IsDead() || !a->Is3DLoaded() || a->IsDisabled()) continue;
				if (std::find(wanted.begin(), wanted.end(), a) != wanted.end() || QuestDriven(a, mine)) continue;
				wanted.push_back(a);
				if (wanted.size() == kSlots) break;
			}
		}
		bool same = !_sync && wanted.size() == _held.size();
		for (std::size_t i = 0; same && i < wanted.size(); ++i) same = _held[i].get().get() == wanted[i];
		if (same) return;
		_sync = false;
		auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
		if (!vm) return;
		RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
		auto args = RE::MakeFunctionArguments(std::vector<RE::Actor*>(wanted));
		if (!vm->DispatchStaticCall("ULANA", "HoldParticipants", args, none)) {
			logger::warn("hold: ULANA.HoldParticipants could not be called");
			return;
		}
		_held.clear();
		for (auto* a : wanted) _held.push_back(a->GetHandle());
		logger::debug("hold: {} participant(s) kept in place", wanted.size());
	}
}
