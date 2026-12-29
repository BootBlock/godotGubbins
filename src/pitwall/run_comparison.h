#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "modules/remote/logic/recorded_run.h"

namespace gubbins::pitwall {

/// How one value of two runs differs.
struct ValueComparison {
	/// Its place in the first run, and in the second one.
	std::size_t in_one = 0;
	std::size_t in_other = 0;
	/// The first step that differs by more than the tolerance, or 0.
	std::int64_t differs_at = 0;
	/// The largest difference inside the tolerance, before that step, and its step.
	double nearly = 0.0;
	std::int64_t nearly_at = 0;
	/// The steps in which it was of another type in both runs, so that nobody knows whether it was the same.
	std::int64_t not_known = 0;
};

struct RunComparison {
	/// Why the runs cannot be compared, or empty.
	std::string problem;
	/// The steps that both runs have.
	std::int64_t from = 0;
	std::int64_t to = 0;
	/// The first step in which the runs got other inputs, or 0.
	std::int64_t other_input_at = 0;
	/// Those that differ come first, by their step.
	std::vector<ValueComparison> values;

	std::int64_t differs_at() const { return values.empty() ? 0 : values.front().differs_at; }
	std::int64_t count_at(std::int64_t step) const;
};

/// A run and the id of its game.
struct NamedRun {
	std::string id;
	remote::RecordedRun run;
};

/// Compares the steps of the same number. Numbers with a fraction may differ by `tolerance`. All others are equal or not.
RunComparison compare_runs(const NamedRun &one, const NamedRun &other, double tolerance);
/// The result in a few sentences.
std::string comparison_head(const RunComparison &found, const NamedRun &one, const NamedRun &other, double tolerance);
/// Each value: where it differs first, with the step before it, or how equal it is.
std::string comparison_body(const RunComparison &found, const NamedRun &one, const NamedRun &other);

} // namespace gubbins::pitwall
