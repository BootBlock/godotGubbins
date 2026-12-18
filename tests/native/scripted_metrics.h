#pragma once

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "modules/diagnose/logic/trigger_program.h"

namespace gubbins::test {

/// Metrics a test scripts: the ids it names exist, each in the slot of its first mention, and each holds the value the
/// test last set (NAN until then, as an unmeasured figure). The native stand-in for the live metrics, so the compiler
/// and the rules engine are tested without an engine.
class ScriptedMetrics : public diagnose::MetricResolver {
public:
	ScriptedMetrics(std::initializer_list<std::string_view> ids) {
		for (std::string_view id : ids) {
			ids_.emplace_back(id);
		}
		values_.assign(ids_.size(), std::numeric_limits<double>::quiet_NaN());
	}

	std::optional<std::uint32_t> resolve(std::string_view id) override {
		for (std::size_t index = 0; index < ids_.size(); ++index) {
			if (ids_[index] == id) {
				++resolved_;
				return static_cast<std::uint32_t>(index);
			}
		}
		return std::nullopt;
	}

	void set(std::string_view id, double value) {
		for (std::size_t index = 0; index < ids_.size(); ++index) {
			if (ids_[index] == id) {
				values_[index] = value;
			}
		}
	}

	std::span<const double> values() const { return values_; }
	/// How many times an id was resolved.
	int resolved() const { return resolved_; }

private:
	std::vector<std::string> ids_;
	std::vector<double> values_;
	int resolved_ = 0;
};

} // namespace gubbins::test
