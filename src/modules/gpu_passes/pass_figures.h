#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/figures/figure_family.h"
#include "core/gubbins_source.h"

namespace gubbins::gpu_passes {

/// The decimal places of a pass's milliseconds: many take a few hundredths of one.
inline constexpr std::int32_t PASS_MS_PRECISION = 3;

/// The GPU time of a pass as figures: `gpu_pass.<path>`, its mean time (ms) over the last
/// `GubbinsSampler.WINDOW_FRAMES` frames that know it, and `.median`, `.p95`, `.p99`, `.worst` (ms) and `.share` (its
/// percent of the frames' GPU time) after the path. The path is a pass's levels, parted by `/`, as a run's result names
/// it. A figure reads NAN while its pass has not run, or where nothing can be measured. Naming one changes nothing;
/// reading one holds the marks (`PassMeter`). A path ending in one of those suffixes reads as that figure of the path
/// before it.
class PassFamily : public FigureFamily {
public:
	/// The root of its ids, reserved for the module in `MODULE_FIGURE_FAMILIES`.
	static constexpr std::string_view ROOT = "gpu_pass";

	std::string_view root() const override { return ROOT; }
	std::optional<Figure> resolve(std::string_view id, const GubbinsHost &host) const override;
	void list_ids(godot::PackedStringArray &ids) const override;
	FamilyNeeds needs() const override { return {}; }
	std::unique_ptr<FigureFeed> make_feed(const GubbinsHost &host) const override;
};

/// The one pass family the module registers.
const PassFamily &pass_family();

/// What the figures of one reader that read the meter have in common: the meter, held while the reader holds them.
class PassMeterFeed : public FigureFeed {
public:
	explicit PassMeterFeed(const FigureFamily &family) : FigureFeed(family) {}
	~PassMeterFeed() override;

	const std::vector<godot::Ref<GubbinsSource>> &sources() const override { return sources_; }
	void restart() override {}
	void set_held(bool held) override;
	void sample(std::int64_t /*now_usec*/, const FigureContext & /*context*/, const GubbinsHost & /*host*/) override {}
	double value(const Figure &figure) const override;
	/// Empty: no figure of the meter is a text.
	const godot::String &text(const Figure & /*figure*/) const override { return text_; }
	double text_band_value(const Figure &figure) const override;

protected:
	bool held() const { return held_; }

private:
	/// None: its figures read the meter, never a source.
	std::vector<godot::Ref<GubbinsSource>> sources_;
	godot::String text_;
	bool held_ = false;
};

class PassFeed : public PassMeterFeed {
public:
	using PassMeterFeed::PassMeterFeed;
	double value(const Figure &figure) const override;
};

} // namespace gubbins::gpu_passes
