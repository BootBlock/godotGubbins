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

/// The GPU time of a pass as figures: `gpu_pass.<path>` of a pair of marks and `gpu_renderer_pass.<path>` of one of the
/// renderer's own, which may have the same path. The id alone is the mean time (ms) over the last
/// `GubbinsSampler.WINDOW_FRAMES` frames that know it, and `.median`, `.p95`, `.p99`, `.worst` (ms) and `.share` (its
/// percent of the frames' GPU time) after the path. The path is a pass's levels, parted by `/`, as a run's result names
/// it. A figure reads NAN while its pass has not run, or where nothing can be measured. Naming one changes nothing;
/// reading one holds the marks (`PassMeter`). A path ending in one of those suffixes reads as that figure of the path
/// before it.
class PassFamily : public FigureFamily {
public:
	/// The figures of the renderer's own passes, or of the pairs of marks.
	explicit PassFamily(bool renderer) : renderer_(renderer) {}

	/// The root of its ids, reserved for the module in `MODULE_FIGURE_FAMILIES`.
	std::string_view root() const override { return renderer_ ? "gpu_renderer_pass" : "gpu_pass"; }
	std::optional<Figure> resolve(std::string_view id, const GubbinsHost &host) const override;
	void list_ids(godot::PackedStringArray &ids) const override;
	FamilyNeeds needs() const override { return {}; }
	std::unique_ptr<FigureFeed> make_feed(const GubbinsHost &host) const override;

private:
	bool renderer_;
};

/// The two pass families the module registers: the pairs of marks, and the renderer's own passes.
const PassFamily &pass_family();
const PassFamily &renderer_pass_family();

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
	PassFeed(const PassFamily &family, bool renderer) : PassMeterFeed(family), renderer_(renderer) {}
	double value(const Figure &figure) const override;

private:
	bool renderer_;
};

} // namespace gubbins::gpu_passes
