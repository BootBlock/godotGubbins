#pragma once

#include <cstdint>
#include <optional>

#include "core/logic/kept_screen_rate.h"

/// A screen whose rate a test changes, and whose answer comes when the test says so.
struct FakeScreen {
	double hz = 60.0;
	/// As on a system where the main thread itself reads it.
	bool answers_at_once = false;
	std::int64_t now_usec = 0;
	int asked = 0;
	int read_at_once = 0;
	std::optional<gubbins::logic::TimedRate> on_its_way{};
	std::optional<gubbins::logic::TimedRate> there{};

	void answer() {
		there = on_its_way;
		on_its_way.reset();
	}
};

/// Reads `FakeScreen` as the worker thread reads the real one.
class FakeRateReader {
public:
	explicit FakeRateReader(FakeScreen &screen) : screen_(screen) {}

	void ask(std::int64_t now_usec) {
		if (!screen_.on_its_way.has_value() && !screen_.there.has_value()) {
			++screen_.asked;
			screen_.on_its_way = { screen_.hz, now_usec };
			if (screen_.answers_at_once) {
				screen_.answer();
			}
		}
	}
	bool claim() {
		if (!screen_.there.has_value()) {
			return false;
		}
		last_ = *screen_.there;
		screen_.there.reset();
		return true;
	}
	const gubbins::logic::TimedRate &in_force() const { return last_; }
	gubbins::logic::TimedRate read() {
		++screen_.read_at_once;
		return { screen_.hz, screen_.now_usec };
	}
	void stop() {}

private:
	FakeScreen &screen_;
	gubbins::logic::TimedRate last_;
};
