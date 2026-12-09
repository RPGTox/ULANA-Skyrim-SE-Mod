#pragma once
// SPDX-License-Identifier: MIT

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include <fmt/ranges.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

using namespace std::literals;
namespace logger = SKSE::log;
using json = nlohmann::json;
