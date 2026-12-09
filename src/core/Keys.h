#pragma once
// SPDX-License-Identifier: MIT
//
// Key names as ULANA's settings write them (W3C KeyboardEvent.code, with Shift+ / Ctrl+ / Alt+ / AltGr+) -> the
// game's key codes, through a game-specific table (Skyrim: DirectInput scan codes).

#include <cstdint>
#include <optional>
#include <string_view>

namespace core
{
	struct KeyChord
	{
		std::uint32_t code = 0;  // the game's key code; 0 = no key
		bool shift = false;
		bool ctrl = false;
		bool alt = false;    // the left Alt key
		bool altGr = false;  // the right Alt key, a modifier of its own: neither Alt nor Ctrl+Alt
		bool Valid() const { return code != 0; }
		bool operator==(const KeyChord&) const = default;
	};

	// One KeyboardEvent.code name -> the game's key code (0 = unknown).
	std::uint32_t KeyCode(std::string_view a_code);
	// "KeyG", "Shift+KeyG", "Ctrl+Alt+F7", "AltGr+KeyK" -> the chord; nullopt for an unknown or empty name.
	std::optional<KeyChord> ParseKey(std::string_view a_name);

	// The modifier keys physically held, as Windows reports them.
	struct HeldModifiers
	{
		bool shift = false;
		bool leftCtrl = false;
		bool rightCtrl = false;
		bool leftAlt = false;
		bool rightAlt = false;
	};
	// A key pressed with these modifiers held -> the chord, by the same rules as ULANA's own hotkeys.
	KeyChord PressedChord(std::uint32_t a_code, const HeldModifiers& a_held);
}
