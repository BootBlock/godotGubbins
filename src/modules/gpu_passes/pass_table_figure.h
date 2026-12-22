#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include <godot_cpp/variant/packed_string_array.hpp>

#include "core/figures/figure_family.h"
#include "core/figures/figure_table.h"
#include "modules/gpu_passes/logic/pass_table.h"
#include "modules/gpu_passes/pass_figures.h"

namespace gubbins::gpu_passes {

/// The table of the costliest passes, `gpu_passes`: each pass that marks time, by its total, with its 95th percentile
/// and its share. A level that only holds passes is left out, so no row is the sum of others.
class PassTableFamily : public FigureFamily {
public:
	static constexpr std::string_view ROOT = "gpu_passes";

	std::string_view root() const override { return ROOT; }
	std::optional<Figure> resolve(std::string_view id, const GubbinsHost &host) const override;
	void list_ids(godot::PackedStringArray &ids) const override;
	FamilyNeeds needs() const override { return {}; }
	std::unique_ptr<FigureFeed> make_feed(const GubbinsHost &host) const override;
};

/// The one table family the module registers.
const PassTableFamily &pass_table_family();

class PassTableFeed : public PassMeterFeed {
public:
	PassTableFeed(const PassTableFamily &family, const GubbinsHost &host);
	/// Writes the table afresh from the meter.
	void sample(std::int64_t now_usec, const FigureContext &context, const GubbinsHost &host) override;
	const FigureTable *table(const Figure & /*figure*/) const override { return &table_; }

private:
	struct Cost {
		PassId pass = NO_PASS;
		double total_ms = 0.0;
	};

	FigureTable table_;
	/// The passes with a time, reused from sample to sample.
	std::vector<Cost> costs_;
};

} // namespace gubbins::gpu_passes
