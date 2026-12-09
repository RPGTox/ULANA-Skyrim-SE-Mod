// SPDX-License-Identifier: MIT
#include "game/LipSync.h"

namespace game::LipSync
{
	namespace
	{
		using core::lip::kShapeCount;

		struct Mouth
		{
			RE::ActorHandle actor;
			std::vector<float> values;  // envelope
			double rateHz = 0;
			double shown = 0;  // smoothed opening
			std::shared_ptr<const core::lip::Track> track;  // phonemes
			time_point start;
		};

		std::vector<Mouth> g_mouths;

		void SetFace(RE::Actor* a_actor, const core::lip::Weights& a_w)
		{
			if (!a_actor || !a_actor->Is3DLoaded()) return;
			auto anim = a_actor->GetFaceGenAnimationData();
			if (!anim) return;
			RE::BSSpinLockGuard guard(anim->lock);
			// The keyframe ("mfg phoneme"): ULANA's lines are no dialogue, so no .lip animates the face meanwhile.
			auto& kf = anim->phenomeKeyFrame;
			for (std::uint32_t i = 0; kf.values && i < kf.count && i < static_cast<std::uint32_t>(kShapeCount); ++i) {
				kf.SetValue(i, a_w[i]);
			}
		}

		// The envelope's opening as Skyrim's two open-mouth shapes.
		core::lip::Weights Open(double a_open)
		{
			core::lip::Weights w{};
			w[core::lip::kAah] = static_cast<float>(a_open * 0.75);
			w[core::lip::kBigAah] = static_cast<float>(std::max(0.0, a_open - 0.5) * 0.8);
			return w;
		}

		void Close(Mouth& a_m) { SetFace(a_m.actor.get().get(), core::lip::Weights{}); }
	}

	void Play(RE::Actor* a_actor, std::vector<float> a_values, double a_rateHz, time_point a_start)
	{
		if (!a_actor || a_values.empty() || a_rateHz <= 0) return;
		Stop(a_actor);
		Mouth m;
		m.actor = a_actor->GetHandle();
		m.values = std::move(a_values);
		m.rateHz = a_rateHz;
		m.start = a_start;
		logger::debug("lip sync (envelope): {} values at {} Hz", m.values.size(), m.rateHz);
		g_mouths.push_back(std::move(m));
	}

	void Play(RE::Actor* a_actor, std::shared_ptr<const core::lip::Track> a_track, time_point a_start)
	{
		if (!a_actor || !a_track) return;
		Stop(a_actor);
		Mouth m;
		m.actor = a_actor->GetHandle();
		logger::debug("lip sync (phonemes): {} phonemes over {} ms", a_track->keys.size(), a_track->durationMs);
		m.track = std::move(a_track);
		m.start = a_start;
		g_mouths.push_back(std::move(m));
	}

	void Stop(RE::Actor* a_actor)
	{
		std::erase_if(g_mouths, [&](Mouth& m) {
			if (a_actor && m.actor.get().get() != a_actor) return false;
			Close(m);
			return true;
		});
	}

	void Tick(time_point a_now)
	{
		std::erase_if(g_mouths, [&](Mouth& m) {
			auto actor = m.actor.get().get();
			if (!actor) return true;
			const double t = std::chrono::duration<double>(a_now - m.start).count();
			if (m.track) {
				core::lip::Weights w;
				if (!core::lip::WeightsAt(*m.track, t * 1000.0, w)) {
					Close(m);
					return true;
				}
				SetFace(actor, w);
				return false;
			}
			const double target = core::lip::EnvelopeAt(m.values, m.rateHz, t);
			if (target < 0) {
				Close(m);
				return true;
			}
			// Opens fast, closes a little slower (no flutter between loud and quiet frames).
			m.shown += (target - m.shown) * (target > m.shown ? 0.6 : 0.35);
			SetFace(actor, Open(m.shown));
			return false;
		});
	}
}
