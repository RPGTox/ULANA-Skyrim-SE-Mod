#pragma once
// SPDX-License-Identifier: MIT
//
// Character context (capabilities.context.characters): the kinds of context the mod tells ULANA about each
// character, which the player switches on or off for the player character and for NPCs in ULANA's Game Mod tab
// (welcome / settings_changed character_context).
//
//   key          text
//   equipment    "Lydia wears Steel Armor and Steel Boots. In hand: Steel Sword (right)."
//
// The blocks ride with the character's facts (characters_update, add_character, player_changed.new), so a change
// of equipment reaches ULANA with the next characters_update (checked every 2 seconds). request_context gets them
// fresh, as context_update, after the world blocks (WorldContext). A kind switched off is neither gathered nor sent.

#include "features/WorldContext.h"

namespace features
{
	inline constexpr const char* kEquipmentKey = "equipment";

	// Adds the switched-on context blocks of a_actor to a_facts (nothing when the facts have no name).
	void AddContext(Context& a_ctx, core::Facts& a_facts, game::ActorId a_actor);

	class CharacterContext final : public Feature
	{
	public:
		explicit CharacterContext(WorldContext& a_world) : _world(a_world) {}

		const char* Name() const override { return "CharacterContext"; }
		core::json Capability() const override;
		void Install(Context& a_ctx) override;

	private:
		WorldContext& _world;
	};
}
