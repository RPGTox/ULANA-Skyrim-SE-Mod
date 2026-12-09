#pragma once
// SPDX-License-Identifier: MIT
//
// The per-frame hook: BSInputDeviceManager::PollInputDevices -> the input event dispatch. Runs every frame on the
// main thread, in game, in menus and at the main menu. Drives the mod's tick and the input filter (block_keys,
// hotkeys).

namespace game::Hooks
{
	bool Install();

	// Called every frame before the input events are dispatched. Main thread.
	void OnFrame(std::function<void()> a_fn);

	// Sees every input event of the frame before the game; returns the filtered list head.
	using InputFilterFn = std::function<RE::InputEvent*(RE::InputEvent* a_head)>;
	void SetInputFilter(InputFilterFn a_fn);
}
