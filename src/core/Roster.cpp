// SPDX-License-Identifier: MIT
#include "core/Roster.h"

#include <algorithm>
#include <cmath>

namespace core
{
	void Roster::Started(const json& a_participants)
	{
		_running = true;
		++_conversation;
		_who.clear();
		_pending.reset();
		if (a_participants.is_array()) {
			for (const auto& p : a_participants) {
				if (p.is_string() && !p.get<std::string>().empty()) _who.insert(p.get<std::string>());
			}
		}
	}

	void Roster::Ended()
	{
		if (_running) ++_conversation;
		_running = false;
		_who.clear();
		_names.clear();
		_pending.reset();
	}

	void Roster::Added(const std::string& a_who)
	{
		if (a_who.empty()) return;
		if (!_running) ++_conversation;
		_running = true;
		_who.insert(a_who);
	}

	void Roster::Removed(const std::string& a_who) { _who.erase(a_who); }

	void Roster::PlayerSwitched(const std::string& a_old, const Facts& a_new)
	{
		if (!_running) return;
		if (!a_new.name.empty()) _who.erase(a_new.name);
		if (!a_new.unique_id.empty()) _who.erase(a_new.unique_id);
		if (!a_old.empty() && a_old != a_new.name) {
			_who.insert(a_old);
			RememberName(a_old, a_old);
		}
	}

	bool Roster::Contains(const Facts& a_f) const
	{
		return (!a_f.unique_id.empty() && _who.contains(a_f.unique_id)) || (!a_f.name.empty() && _who.contains(a_f.name));
	}

	void Roster::SwitchReported(const std::string& a_old, const Facts& a_new, double a_delayS, SteadyTime a_now)
	{
		if (!_running) {
			_pending.reset();
			return;
		}
		// As ULANA: the delay rounded to milliseconds, counted from this report.
		const auto delay = std::chrono::milliseconds(std::llround(std::max(0.0, a_delayS) * 1000.0));
		std::string from = _pending ? _pending->from : a_old;
		_pending = PendingSwitch{ std::move(from), a_new, a_now + delay };
		if (delay.count() == 0) Tick(a_now);
	}

	void Roster::Tick(SteadyTime a_now)
	{
		if (!_pending || a_now < _pending->due) return;
		const PendingSwitch p = std::move(*_pending);
		_pending.reset();
		PlayerSwitched(p.from, p.to);  // back on the first character: nothing changes
	}

	std::vector<std::string> Roster::AddressesOf(const Facts& a_f) const
	{
		std::vector<std::string> out;
		if (!_running) return out;
		if (!a_f.name.empty() && _who.contains(a_f.name)) out.push_back(a_f.name);
		if (!a_f.unique_id.empty() && _who.contains(a_f.unique_id)) out.push_back(a_f.unique_id);
		return out;
	}

	void Roster::RememberName(const std::string& a_who, const std::string& a_name)
	{
		if (a_who.empty() || a_name.empty()) return;
		if (_names.size() > 256) _names.clear();
		_names[a_who] = a_name;
	}

	std::string Roster::NameOf(const std::string& a_who) const
	{
		auto it = _names.find(a_who);
		return it != _names.end() ? it->second : a_who;
	}
}
