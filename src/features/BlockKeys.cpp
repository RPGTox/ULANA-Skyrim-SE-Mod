// SPDX-License-Identifier: MIT
#include "features/BlockKeys.h"

#include "core/Keys.h"
#include "core/Manifest.h"

namespace features
{
	core::json BlockKeys::Capability() const
	{
		return { { "block_keys", { { "max_s", core::manifest::kBlockKeysMaxS } } } };
	}

	void BlockKeys::Install(Context& a_ctx)
	{
		Feature::Install(a_ctx);
		Link().OnBlockKeys([this](bool a_on, const std::string& a_reason, const std::vector<std::string>& a_except) {
			std::set<std::uint32_t> except;
			for (const auto& name : a_except) {
				if (auto k = core::ParseKey(name)) except.insert(k->code);
			}
			core::log::Info("block_keys {} ({})", a_on ? "on" : "off", a_reason);
			Game().BlockKeys(a_on, except);
		});
	}
}
