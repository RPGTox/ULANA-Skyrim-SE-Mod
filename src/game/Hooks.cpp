// SPDX-License-Identifier: MIT
#include "game/Hooks.h"

namespace game::Hooks
{
	namespace
	{
		std::vector<std::function<void()>> g_frame;
		InputFilterFn g_filter;

		struct DispatchInput
		{
			// PollInputDevices + 0x7B: call <dispatch>(BSInputDeviceManager* this, InputEvent** head).
			static void thunk(RE::BSTEventSource<RE::InputEvent*>* a_source, RE::InputEvent** a_events)
			{
				for (auto& fn : g_frame) {
					try {
						fn();
					} catch (const std::exception& e) {
						// Never let an exception unwind into the engine's frame.
						logger::error("frame: {}", e.what());
					}
				}
				if (!g_filter || !a_events || !*a_events) {
					func(a_source, a_events);
					return;
				}
				// The filter may relink the frame's events; the original links are restored after the dispatch.
				std::vector<std::pair<RE::InputEvent*, RE::InputEvent*>> links;
				for (auto e = *a_events; e; e = e->next) {
					links.emplace_back(e, e->next);
				}
				RE::InputEvent* head = *a_events;
				try {
					head = g_filter(*a_events);
				} catch (const std::exception& e) {
					logger::error("input filter: {}", e.what());
					for (auto& [e2, next] : links) {
						e2->next = next;
					}
					head = *a_events;
				}
				RE::InputEvent* filtered = head;
				func(a_source, &filtered);
				for (auto& [e, next] : links) {
					e->next = next;
				}
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};
	}

	void OnFrame(std::function<void()> a_fn) { g_frame.push_back(std::move(a_fn)); }
	void SetInputFilter(InputFilterFn a_fn) { g_filter = std::move(a_fn); }

	bool Install()
	{
		REL::Relocation<std::uintptr_t> site{ REL::RelocationID(67315, 68617), 0x7B };
		if (*reinterpret_cast<const std::uint8_t*>(site.address()) != 0xE8) {
			logger::critical("input dispatch hook site is not a call on this game version: ULANA stays off");
			return false;
		}
		auto& trampoline = SKSE::GetTrampoline();
		SKSE::AllocTrampoline(64);
		DispatchInput::func = trampoline.write_call<5>(site.address(), DispatchInput::thunk);
		logger::info("input dispatch hook installed");
		return true;
	}
}
