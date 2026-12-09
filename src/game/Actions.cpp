// SPDX-License-Identifier: MIT
#include "game/Actions.h"

namespace game::Actions
{
	namespace
	{
		std::map<RE::FormID, std::int32_t> g_rankBefore;  // offended actor -> rank before (co-save)
		std::mutex g_rankLock;

		constexpr std::uint32_t kCosaveId = 'ULNA';
		constexpr std::uint32_t kRanksRecord = 'RNKS';
		constexpr std::uint32_t kRanksVersion = 1;

		using Result = std::function<void(const RE::BSScript::Variable&)>;

		class Callback final : public RE::BSScript::IStackCallbackFunctor
		{
		public:
			explicit Callback(Result a_done) : _done(std::move(a_done)) {}
			void operator()(RE::BSScript::Variable a_result) override
			{
				// VM thread -> main thread
				SKSE::GetTaskInterface()->AddTask([done = _done, a_result]() { done(a_result); });
			}
			void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}

		private:
			Result _done;
		};

		template <class... Args>
		bool CallStatic(const char* a_fn, Result a_done, Args... a_args)
		{
			auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
			if (!vm) return false;
			RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb{ new Callback(std::move(a_done)) };
			auto args = RE::MakeFunctionArguments(std::forward<Args>(a_args)...);
			return vm->DispatchStaticCall("ULANA", a_fn, args, cb);
		}

		void OnSave(SKSE::SerializationInterface* a_intfc)
		{
			std::lock_guard lk(g_rankLock);
			if (!a_intfc->OpenRecord(kRanksRecord, kRanksVersion)) return;
			const auto n = static_cast<std::uint32_t>(g_rankBefore.size());
			a_intfc->WriteRecordData(n);
			for (const auto& [form, rank] : g_rankBefore) {
				a_intfc->WriteRecordData(form);
				a_intfc->WriteRecordData(rank);
			}
		}

		void OnLoad(SKSE::SerializationInterface* a_intfc)
		{
			std::lock_guard lk(g_rankLock);
			g_rankBefore.clear();
			std::uint32_t type, version, length;
			while (a_intfc->GetNextRecordInfo(type, version, length)) {
				if (type != kRanksRecord || version != kRanksVersion) continue;
				std::uint32_t n = 0;
				if (length < sizeof(n) || a_intfc->ReadRecordData(n) != sizeof(n)) continue;
				n = std::min<std::uint32_t>(n, (length - sizeof(n)) / 8);  // a damaged record cannot run long
				for (std::uint32_t i = 0; i < n; ++i) {
					RE::FormID form = 0, resolved = 0;
					std::int32_t rank = 0;
					if (a_intfc->ReadRecordData(form) != sizeof(form) || a_intfc->ReadRecordData(rank) != sizeof(rank)) break;
					if (a_intfc->ResolveFormID(form, resolved)) g_rankBefore[resolved] = rank;
				}
			}
		}

		void OnRevert(SKSE::SerializationInterface*)
		{
			std::lock_guard lk(g_rankLock);
			g_rankBefore.clear();
		}
	}

	void Perform(const std::string& a_action, RE::Actor* a_actor, std::function<void(bool, const std::string&)> a_done)
	{
		if (!a_actor) return a_done(false, "no actor");
		const RE::FormID formId = a_actor->GetFormID();
		// ULANA.psc's functions answer "" on success, else why not.
		auto stringResult = [a_done](const RE::BSScript::Variable& r) {
			const std::string why = r.IsString() ? std::string(r.GetString()) : std::string("script error");
			a_done(why.empty(), why);
		};
		bool dispatched = false;
		if (a_action == "follow") {
			dispatched = CallStatic("Follow", stringResult, a_actor);
		} else if (a_action == "inventory") {
			dispatched = CallStatic("OpenInventory", stringResult, a_actor);
		} else if (a_action == "offended") {
			dispatched = CallStatic(
				"Offend", [a_done, formId](const RE::BSScript::Variable& r) {
					if (r.IsInt()) {
						std::lock_guard lk(g_rankLock);
						g_rankBefore.try_emplace(formId, r.GetSInt());  // the first offence's rank is the one to restore
					}
					a_done(r.IsInt(), r.IsInt() ? "" : "script error");
				},
				a_actor);
		} else if (a_action == "forgiven") {
			std::optional<std::int32_t> before;
			{
				std::lock_guard lk(g_rankLock);
				if (auto it = g_rankBefore.find(formId); it != g_rankBefore.end()) before = it->second;
			}
			if (!before) return a_done(true, "");  // nothing to undo
			dispatched = CallStatic(
				"Forgive",
				[a_done, formId](const RE::BSScript::Variable&) {
					{
						std::lock_guard lk(g_rankLock);
						g_rankBefore.erase(formId);
					}
					a_done(true, "");
				},
				a_actor, *before);
		} else {
			return a_done(false, "unknown action " + a_action);
		}
		if (!dispatched) a_done(false, "the game's script engine refused the call");
	}

	void InstallSerialization()
	{
		auto ser = SKSE::GetSerializationInterface();
		ser->SetUniqueID(kCosaveId);
		ser->SetSaveCallback(OnSave);
		ser->SetLoadCallback(OnLoad);
		ser->SetRevertCallback(OnRevert);
	}
}
