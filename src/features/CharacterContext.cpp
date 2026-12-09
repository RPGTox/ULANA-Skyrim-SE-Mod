// SPDX-License-Identifier: MIT
#include "features/CharacterContext.h"

#include "core/Address.h"
#include "core/Messages.h"

namespace features
{
	using core::json;

	void AddContext(Context& a_ctx, core::Facts& a_facts, game::ActorId a_actor)
	{
		if (a_facts.name.empty() || a_actor == game::kNoActor) return;
		if (a_ctx.link.GetState().ContextEnabled(kEquipmentKey, a_facts.is_player)) {
			const auto e = a_ctx.game.EquipmentOf(a_actor);
			a_facts.context.push_back({ kEquipmentKey, core::texts::Equipment(a_facts.name, e.worn, e.right, e.left), std::nullopt, "" });
		}
	}

	json CharacterContext::Capability() const
	{
		json keys = json::array();
		keys.push_back({ { "key", kEquipmentKey },
			{ "description", "What the character wears (armor, clothing, jewelry) and has in hand (weapons, spells, a torch)." } });
		return { { "context", { { "characters", std::move(keys) } } } };
	}

	void CharacterContext::Install(Context& a_ctx)
	{
		Feature::Install(a_ctx);
		// Before a model call ULANA asks for the participants' context and waits for the reply (context_wait_ms):
		// the world blocks, then one context_update per character, the last one as the reply, so every block is in
		// when ULANA goes on.
		Link().On("request_context", [this](const json& a_data, const link::Envelope& a_env) {
			std::vector<std::string> who;
			if (auto it = a_data.find("characters"); it != a_data.end() && it->is_array()) {
				for (const auto& c : *it) {
					if (c.is_string()) who.push_back(c.get<std::string>());
				}
			} else {
				who.assign(Roster().All().begin(), Roster().All().end());
			}
			std::vector<json> updates;
			if (auto world = _world.Current(); !world.empty()) updates.push_back(core::msg::ContextUpdate("", world));
			for (const auto& w : who) {
				const auto a = Game().Find(w);
				if (a == game::kNoActor) continue;
				auto f = Game().FactsOf(a);
				AddContext(Ctx(), f, a);
				if (!f.context.empty()) updates.push_back(core::msg::ContextUpdate(core::Who(f), f.context));
			}
			if (updates.empty()) {
				Link().Reply("context_update", core::msg::ContextUpdate("", {}), a_env.id);
				return;
			}
			for (std::size_t i = 0; i + 1 < updates.size(); ++i) Link().Fact("context_update", updates[i]);
			Link().Reply("context_update", std::move(updates.back()), a_env.id);
		});
	}
}
