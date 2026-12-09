// SPDX-License-Identifier: MIT
#include "core/Wav.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace core
{
	double WavDurationS(std::string_view a_b)
	{
		auto u32 = [&](std::size_t o) -> std::uint32_t {
			return static_cast<std::uint32_t>(static_cast<unsigned char>(a_b[o])) |
			       static_cast<std::uint32_t>(static_cast<unsigned char>(a_b[o + 1])) << 8 |
			       static_cast<std::uint32_t>(static_cast<unsigned char>(a_b[o + 2])) << 16 |
			       static_cast<std::uint32_t>(static_cast<unsigned char>(a_b[o + 3])) << 24;
		};
		if (a_b.size() < 12 || a_b.substr(0, 4) != "RIFF" || a_b.substr(8, 4) != "WAVE") {
			return -1.0;
		}
		std::uint32_t byteRate = 0;
		for (std::size_t o = 12; o + 8 <= a_b.size();) {
			const auto id = a_b.substr(o, 4);
			const std::uint32_t len = u32(o + 4);
			if (id == "fmt " && len >= 16 && o + 8 + 12 <= a_b.size()) {
				byteRate = u32(o + 8 + 8);
			} else if (id == "data") {
				if (byteRate == 0) {
					return -1.0;
				}
				const std::size_t have = a_b.size() - (o + 8);
				return static_cast<double>(std::min<std::size_t>(len, have)) / byteRate;
			}
			o += 8 + static_cast<std::size_t>(len) + (len & 1);
		}
		return -1.0;
	}

	double WavFileDurationS(const std::string& a_utf8Path)
	{
		std::ifstream in(std::filesystem::path(std::u8string(a_utf8Path.begin(), a_utf8Path.end())), std::ios::binary);
		if (!in) {
			return -1.0;
		}
		const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		return WavDurationS(bytes);
	}
}
