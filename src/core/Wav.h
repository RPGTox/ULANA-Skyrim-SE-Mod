#pragma once
// SPDX-License-Identifier: MIT
//
// The length of a voice clip ULANA staged (a PCM .wav: RIFF "fmt " + "data" chunks).

#include <string>
#include <string_view>

namespace core
{
	// Length in seconds of a PCM .wav held in memory; < 0 when it is not one.
	double WavDurationS(std::string_view a_bytes);
	// The same for a file (UTF-8 path); < 0 when it cannot be read or is not a .wav.
	double WavFileDurationS(const std::string& a_utf8Path);
}
