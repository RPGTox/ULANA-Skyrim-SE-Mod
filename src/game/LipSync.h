#pragma once
// SPDX-License-Identifier: MIT
//
// Lip sync on the speaker's face: every frame the face's phoneme keyframe (the one "mfg phoneme" sets) gets the
// line's mouth shapes, counted from the moment the voice is heard. From ULANA's phoneme timings (core::lip), else
// from the envelope (the voice's loudness). NPCs and the player alike; no .lip file is involved. Main thread.

#include "core/Clock.h"
#include "core/LipTrack.h"

namespace game::LipSync
{
	using time_point = core::GameClock::time_point;

	void Play(RE::Actor* a_actor, std::vector<float> a_values, double a_rateHz, time_point a_start);
	void Play(RE::Actor* a_actor, std::shared_ptr<const core::lip::Track> a_track, time_point a_start);
	// Closes and forgets a_actor's mouth (nullptr: every mouth).
	void Stop(RE::Actor* a_actor);
	// Per frame (a_now: game clock): moves the speaking mouths, closes them when their line is over.
	void Tick(time_point a_now);
}
