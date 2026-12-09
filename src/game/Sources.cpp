// SPDX-License-Identifier: MIT
#include "game/Sources.h"

#include "core/Facts.h"
#include "game/Forms.h"
#include "game/Voices.h"

namespace game::Sources
{
	namespace
	{
		using clock = std::chrono::steady_clock;
		using Kind = WorldEvent::Kind;

		std::function<void(const WorldEvent&)> g_world;
		std::function<void(const VanillaLine&)> g_lines;
		std::function<void(const ModEvent&)> g_mods;

		struct LastHit
		{
			RE::ActorHandle attacker;
			clock::time_point when;
		};
		std::unordered_map<RE::FormID, LastHit> g_lastHit;  // victim -> last attacker (killer fallback)
		std::set<RE::FormID> g_deathsSeen;
		std::atomic<bool> g_playerNameFromBase{ false };

		RE::Actor* AsActor(RE::TESObjectREFR* a_ref) { return a_ref ? a_ref->As<RE::Actor>() : nullptr; }
		ActorId Id(RE::TESObjectREFR* a_ref) { return a_ref ? a_ref->GetFormID() : kNoActor; }

		std::string NameOfForm(RE::TESForm* a_form)
		{
			const char* n = a_form ? a_form->GetName() : nullptr;
			return n ? core::ToUtf8(n) : std::string();
		}

		// "Lydia", or "Ulfric's Flame Atronach" for a summon / commanded actor.
		std::string FullName(RE::Actor* a_actor)
		{
			if (!a_actor) return {};
			std::string name = NameOf(a_actor);
			if (a_actor->IsCommandedActor()) {
				if (auto owner = a_actor->GetCommandingActor()) return std::format("{}'s {}", NameOf(owner.get()), name);
			}
			return name;
		}

		ActorId OwnerOf(RE::Actor* a_actor)
		{
			if (a_actor && a_actor->IsCommandedActor()) {
				if (auto owner = a_actor->GetCommandingActor()) return owner->GetFormID();
			}
			return kNoActor;
		}

		RE::Actor* ResolveKiller(RE::Actor* a_dying, RE::TESObjectREFR* a_eventKiller)
		{
			if (auto k = AsActor(a_eventKiller); k && k != a_dying) return k;
			if (auto k = a_dying->GetKiller(); k && k != a_dying) return k;
			// Deaths the engine reports without a killer (bleeding, burning, some scripted damage): the last actor
			// who hit the victim in the last 15 seconds.
			if (auto it = g_lastHit.find(a_dying->GetFormID()); it != g_lastHit.end() && clock::now() - it->second.when < 15s) {
				if (auto k = it->second.attacker.get().get(); k && k != a_dying) return k;
			}
			return nullptr;
		}

		void Emit(const WorldEvent& a_e)
		{
			if (g_world) g_world(a_e);
		}

		// ---- world events ----

		void Handle(const RE::TESDeathEvent* a_e)
		{
			auto dying = a_e ? AsActor(a_e->actorDying.get()) : nullptr;
			if (!dying) return;
			// The event comes twice (dying, then dead): the first one only.
			const bool first = g_deathsSeen.insert(dying->GetFormID()).second;
			if (a_e->dead) g_deathsSeen.erase(dying->GetFormID());
			if (!first) return;
			auto killer = ResolveKiller(dying, a_e->actorKiller.get());
			Emit({ Kind::kDeath, dying->GetFormID(), Id(killer), OwnerOf(killer), NameOf(dying), FullName(killer) });
			g_lastHit.erase(dying->GetFormID());
		}

		void Handle(const RE::TESHitEvent* a_e)
		{
			auto target = AsActor(a_e->target.get());
			auto cause = AsActor(a_e->cause.get());
			if (!target || !cause || target == cause) return;
			g_lastHit[target->GetFormID()] = { cause->GetHandle(), clock::now() };
			if (g_lastHit.size() > 256) g_lastHit.clear();
			WorldEvent e{ Kind::kHit, target->GetFormID(), cause->GetFormID(), OwnerOf(cause), NameOf(target), FullName(cause) };
			// A weapon is never named ("Lydia hits a bandit."); a spell is.
			if (auto source = RE::TESForm::LookupByID(a_e->source); source && !source->IsWeapon()) e.what = NameOfForm(source);
			Emit(e);
		}

		void Handle(const RE::TESCombatEvent* a_e)
		{
			auto actor = AsActor(a_e->actor.get());
			if (!actor) return;
			const auto state = a_e->newState.get();
			if (state == RE::ACTOR_COMBAT_STATE::kCombat) {
				auto target = a_e->targetActor.get();
				Emit({ Kind::kCombatStart, actor->GetFormID(), Id(target), kNoActor, NameOf(actor), target ? NameOf(target) : std::string() });
			} else if (state == RE::ACTOR_COMBAT_STATE::kNone) {
				Emit({ Kind::kCombatEnd, actor->GetFormID(), kNoActor, kNoActor, NameOf(actor) });
			}
		}

		void Handle(const RE::TESContainerChangedEvent* a_e)
		{
			constexpr RE::FormID kPlayer = 0x14;
			if (!a_e->oldContainer || !a_e->newContainer || (a_e->oldContainer != kPlayer && a_e->newContainer != kPlayer)) return;
			auto from = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_e->oldContainer);
			auto to = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_e->newContainer);
			if (!AsActor(from) || !AsActor(to)) return;
			WorldEvent e{ Kind::kItem, from->GetFormID(), to->GetFormID(), kNoActor, NameOf(from), NameOf(to) };
			e.what = NameOfForm(RE::TESForm::LookupByID(a_e->baseObj));
			e.count = a_e->itemCount;
			Emit(e);
		}

		void Handle(const RE::TESSpellCastEvent* a_e)
		{
			auto caster = AsActor(a_e->object.get());
			auto spell = RE::TESForm::LookupByID(a_e->spell);
			if (!caster || !spell) return;
			if (auto file = spell->GetFile(0); file && file->GetFilename() == Forms::kPluginName) {
				return;  // the mod's own powers and spells
			}
			WorldEvent e{ Kind::kSpell, caster->GetFormID(), kNoActor, kNoActor, NameOf(caster) };
			e.what = NameOfForm(spell);
			Emit(e);
		}

		void Handle(const RE::TESActorLocationChangeEvent* a_e)
		{
			auto actor = AsActor(a_e->actor.get());
			if (!actor || !actor->IsPlayerRef() || !a_e->newLoc) return;
			WorldEvent e{ Kind::kLocation, actor->GetFormID(), kNoActor, kNoActor, NameOf(actor) };
			e.what = NameOfForm(a_e->newLoc);
			Emit(e);
		}

		void Handle(const RE::TESEnterBleedoutEvent* a_e)
		{
			auto actor = AsActor(a_e->actor.get());
			if (!actor) return;
			RE::Actor* attacker = nullptr;
			if (auto it = g_lastHit.find(actor->GetFormID()); it != g_lastHit.end() && clock::now() - it->second.when < 15s) {
				attacker = it->second.attacker.get().get();
			}
			Emit({ Kind::kDowned, actor->GetFormID(), Id(attacker), OwnerOf(attacker), NameOf(actor), FullName(attacker) });
		}

		void Handle(const RE::TESFastTravelEndEvent*)
		{
			auto player = RE::PlayerCharacter::GetSingleton();
			Emit({ Kind::kFastTravel, Id(player), kNoActor, kNoActor, NameOf(player) });
		}

		// ---- the game's own dialogue lines ----

		struct Pending
		{
			RE::ObjectRefHandle speaker;
			RE::FormID info = 0;
			int frames = 0;
		};
		constexpr int kRetryFrames = 30;  // about half a second to find a line's text after its start
		std::vector<Pending> g_pending;
		const void* g_lastChoice = nullptr;  // the dialogue menu entry whose player line was told
		RE::FormID g_lastChoiceInfo = 0;

		// One line of text: whitespace collapsed, game text to UTF-8.
		std::string Clean(std::string_view a_text)
		{
			std::string out;
			bool space = false;
			for (char c : a_text) {
				if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
					space = !out.empty();
					continue;
				}
				if (space) out.push_back(' ');
				space = false;
				out.push_back(c);
			}
			return out.empty() ? out : core::ToUtf8(out);
		}

		// Every response of a topic info, in order.
		std::string Join(RE::BSSimpleList<RE::DialogueResponse*>& a_list)
		{
			std::string out;
			for (auto r : a_list) {
				if (!r || r->text.empty()) continue;
				if (!out.empty()) out.push_back(' ');
				out += r->text.c_str();
			}
			return Clean(out);
		}

		bool Same(RE::TESTopicInfo* a_info, RE::FormID a_id) { return a_info && a_info->GetFormID() == a_id; }

		RE::MenuTopicManager::Dialogue* MenuEntry(RE::Actor* a_actor, RE::FormID a_info)
		{
			auto menu = RE::MenuTopicManager::GetSingleton();
			if (!menu || !menu->lastSelectedDialogue) return nullptr;
			const auto handle = a_actor->GetHandle();
			if (menu->speaker != handle && menu->lastSpeaker != handle) return nullptr;
			auto d = menu->lastSelectedDialogue;
			return Same(d->parentTopicInfo, a_info) ? d : nullptr;
		}

		std::string TextOf(RE::Actor* a_actor, RE::FormID a_info, RE::TESTopic** a_topic)
		{
			if (auto say = a_actor->extraList.GetByType<RE::ExtraSayToTopicInfo>(); say && say->item && Same(say->item->info, a_info)) {
				if (auto t = Join(say->item->responses); !t.empty()) {
					*a_topic = say->item->topic ? say->item->topic : say->topic;
					return t;
				}
			}
			if (auto d = MenuEntry(a_actor, a_info)) {
				if (auto t = Join(d->responses); !t.empty()) {
					*a_topic = d->parentTopic;
					return t;
				}
			}
			return {};
		}

		// True when done with this line (told, or not a dialogue line); false: its text is not readable yet.
		bool Resolve(const Pending& a_p)
		{
			auto ref = a_p.speaker.get();
			auto actor = ref ? ref->As<RE::Actor>() : nullptr;
			if (!actor) return true;
			RE::TESTopic* topic = nullptr;
			const std::string text = TextOf(actor, a_p.info, &topic);
			if (text.empty()) return false;
			if (!Voices::DialogueLine(actor, topic)) return true;  // chatter, barks
			if (auto file = topic ? topic->GetFile(0) : nullptr; file && file->GetFilename() == Forms::kPluginName) {
				return true;  // ULANA.esp's own lines
			}
			VanillaLine line{ actor->GetFormID(), text };
			if (!actor->IsPlayerRef()) {
				auto menu = RE::MenuTopicManager::GetSingleton();
				const auto handle = actor->GetHandle();
				if (menu && menu->menuOpen && (menu->speaker == handle || menu->lastSpeaker == handle)) {
					line.listener = 0x14;
					if (auto d = MenuEntry(actor, a_p.info); d && (d != g_lastChoice || g_lastChoiceInfo != a_p.info)) {
						g_lastChoice = d;
						g_lastChoiceInfo = a_p.info;
						line.choice = Clean(d->topicText.c_str());
					}
				}
			}
			if (g_lines) g_lines(line);
			return true;
		}

		// ---- other mods' events ----

		std::string SourceOf(RE::TESForm* a_sender)
		{
			if (a_sender) {
				if (auto file = a_sender->GetFile(0)) return std::string(file->GetFilename());
			}
			return {};
		}

		// ---- sinks: every event is copied and handled on the main thread ----

		template <class F>
		void OnMain(F&& a_fn)
		{
			SKSE::GetTaskInterface()->AddTask([fn = std::forward<F>(a_fn)]() {
				try {
					fn();
				} catch (const std::exception& ex) {
					logger::error("game event skipped: {}", ex.what());
				}
			});
		}

		struct Sinks final :
			public RE::BSTEventSink<RE::TESDeathEvent>,
			public RE::BSTEventSink<RE::TESHitEvent>,
			public RE::BSTEventSink<RE::TESCombatEvent>,
			public RE::BSTEventSink<RE::TESContainerChangedEvent>,
			public RE::BSTEventSink<RE::TESSpellCastEvent>,
			public RE::BSTEventSink<RE::TESActorLocationChangeEvent>,
			public RE::BSTEventSink<RE::TESEnterBleedoutEvent>,
			public RE::BSTEventSink<RE::TESFastTravelEndEvent>,
			public RE::BSTEventSink<RE::TESTopicInfoEvent>,
			public RE::BSTEventSink<SKSE::ModCallbackEvent>
		{
			static Sinks* Get()
			{
				static Sinks s;
				return &s;
			}

			using Ctl = RE::BSEventNotifyControl;

			template <class T>
			static Ctl Defer(const T* a_e)
			{
				if (a_e) OnMain([ev = *a_e]() { Handle(&ev); });
				return Ctl::kContinue;
			}

			Ctl ProcessEvent(const RE::TESDeathEvent* a_e, RE::BSTEventSource<RE::TESDeathEvent>*) override { return Defer(a_e); }
			Ctl ProcessEvent(const RE::TESHitEvent* a_e, RE::BSTEventSource<RE::TESHitEvent>*) override { return Defer(a_e); }
			Ctl ProcessEvent(const RE::TESCombatEvent* a_e, RE::BSTEventSource<RE::TESCombatEvent>*) override { return Defer(a_e); }
			Ctl ProcessEvent(const RE::TESContainerChangedEvent* a_e, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override { return Defer(a_e); }
			Ctl ProcessEvent(const RE::TESSpellCastEvent* a_e, RE::BSTEventSource<RE::TESSpellCastEvent>*) override { return Defer(a_e); }
			Ctl ProcessEvent(const RE::TESActorLocationChangeEvent* a_e, RE::BSTEventSource<RE::TESActorLocationChangeEvent>*) override { return Defer(a_e); }
			Ctl ProcessEvent(const RE::TESEnterBleedoutEvent* a_e, RE::BSTEventSource<RE::TESEnterBleedoutEvent>*) override { return Defer(a_e); }
			Ctl ProcessEvent(const RE::TESFastTravelEndEvent* a_e, RE::BSTEventSource<RE::TESFastTravelEndEvent>*) override { return Defer(a_e); }

			Ctl ProcessEvent(const RE::TESTopicInfoEvent* a_e, RE::BSTEventSource<RE::TESTopicInfoEvent>*) override
			{
				if (a_e && a_e->speakerRef && a_e->type.get() == RE::TESTopicInfoEvent::TopicInfoEventType::kTopicBegin) {
					Pending p{ a_e->speakerRef->GetHandle(), a_e->topicInfoFormID, 0 };
					OnMain([p]() {
						if (g_lines && !Resolve(p)) g_pending.push_back(p);
					});
				}
				return Ctl::kContinue;
			}

			Ctl ProcessEvent(const SKSE::ModCallbackEvent* a_e, RE::BSTEventSource<SKSE::ModCallbackEvent>*) override
			{
				if (a_e && !a_e->eventName.empty()) {
					ModEvent m{ a_e->eventName.c_str(), a_e->strArg.empty() ? std::string() : core::ToUtf8(a_e->strArg.c_str()),
						SourceOf(a_e->sender) };
					OnMain([m = std::move(m)]() {
						if (g_mods) g_mods(m);
					});
				}
				return Ctl::kContinue;
			}
		};
	}

	void SetPlayerNameFromBase(bool a_on) { g_playerNameFromBase = a_on; }
	bool PlayerNameFromBase() { return g_playerNameFromBase; }

	std::string NameOf(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) return {};
		if (a_ref->IsPlayerRef() && g_playerNameFromBase) {
			// A character-switching mod renamed the base: the reference's display name can be a stale override.
			const auto base = a_ref->GetBaseObject();
			const char* b = base ? base->GetName() : nullptr;
			const char* d = a_ref->GetDisplayFullName();
			if (auto n = core::PlayerName(core::ToUtf8(d ? d : ""), core::ToUtf8(b ? b : ""), true); !n.empty()) return n;
		}
		// The name the player sees (a renamed follower keeps the new name); an unnamed actor is "Someone".
		if (const char* n = a_ref->GetDisplayFullName(); n && *n) return core::ToUtf8(n);
		if (auto base = a_ref->GetBaseObject(); base && base->GetName() && *base->GetName()) return core::ToUtf8(base->GetName());
		return a_ref->As<RE::Actor>() ? "Someone" : "something";
	}

	void Install(std::function<void(const WorldEvent&)> a_world, std::function<void(const VanillaLine&)> a_lines,
		std::function<void(const ModEvent&)> a_mods)
	{
		g_world = std::move(a_world);
		g_lines = std::move(a_lines);
		g_mods = std::move(a_mods);
		auto src = RE::ScriptEventSourceHolder::GetSingleton();
		auto s = Sinks::Get();
		src->AddEventSink<RE::TESDeathEvent>(s);
		src->AddEventSink<RE::TESHitEvent>(s);
		src->AddEventSink<RE::TESCombatEvent>(s);
		src->AddEventSink<RE::TESContainerChangedEvent>(s);
		src->AddEventSink<RE::TESSpellCastEvent>(s);
		src->AddEventSink<RE::TESActorLocationChangeEvent>(s);
		src->AddEventSink<RE::TESEnterBleedoutEvent>(s);
		src->AddEventSink<RE::TESFastTravelEndEvent>(s);
		src->AddEventSink<RE::TESTopicInfoEvent>(s);
		if (auto mods = SKSE::GetModCallbackEventSource()) {
			mods->AddEventSink(s);
		} else {
			logger::warn("no mod event source: other mods' events are not heard");
		}
	}

	void Tick()
	{
		if (g_pending.empty()) return;
		std::erase_if(g_pending, [](Pending& p) { return Resolve(p) || ++p.frames >= kRetryFrames; });
	}
}
