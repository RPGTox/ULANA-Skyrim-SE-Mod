#pragma once
// SPDX-License-Identifier: MIT
//
// ULANA's block_keys (the player types in ULANA's overlay: the game's keys are held, except the listed ones).
// The SDK always undoes it: connection lost, ULANA silent, max_s, Link::Stop.

#include "features/Feature.h"

namespace features
{
	class BlockKeys final : public Feature
	{
	public:
		const char* Name() const override { return "BlockKeys"; }
		core::json Capability() const override;
		void Install(Context& a_ctx) override;
	};
}
