#pragma once
// SPDX-License-Identifier: MIT
//
// The actions in Skyrim, done by ULANA.psc's static functions: follow, inventory, offended (faction rank lowered,
// the rank before kept in the co-save) and forgiven (that rank restored).

namespace game::Actions
{
	// a_done(success, technical detail) on the main thread, maybe later (Papyrus).
	void Perform(const std::string& a_action, RE::Actor* a_actor, std::function<void(bool, const std::string&)> a_done);
	// The co-save record ('ULNA' / 'RNKS'): installed at plugin load.
	void InstallSerialization();
}
