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

namespace gubbins::capture {

/// The hitch recorder's figure, the capture module's second family in the figure catalogue: `hitches`, the hitches
/// recorded in the last 60 seconds. Reading it never holds the recorder (only an open panel or overlay does, so a
/// rule never turns it on): it reads unmeasured while nothing holds it.
class HitchFamily : public FigureFamily {
public:
	/// The root of its id, reserved for the capture module in `MODULE_FIGURE_FAMILIES`, and its one figure's id.
	static constexpr std::string_view ROOT = "hitches";

	std::string_view root() const override { return ROOT; }
	std::optional<Figure> resolve(std::string_view id, const GubbinsHost &host) const override;
	void list_ids(godot::PackedStringArray &ids) const override;
	FamilyNeeds needs() const override { return {}; }
	std::unique_ptr<FigureFeed> make_feed(const GubbinsHost &host) const override;
};

/// The one hitch family the capture module registers.
const HitchFamily &hitch_family();

/// The hitch figure of one reader, read from the shared hitch recorder: nothing gathered of its own, nothing held.
class HitchFeed : public FigureFeed {
public:
	explicit HitchFeed(const HitchFamily &family) : FigureFeed(family) {}

	const std::vector<godot::Ref<GubbinsSource>> &sources() const override { return sources_; }
	void restart() override {}
	void sample(std::int64_t /*now_usec*/, const FigureContext & /*context*/, const GubbinsHost & /*host*/) override {}

	/// The hitches recorded in the last minute; NAN while the recorder is not held.
	double value(const Figure &figure) const override;
	/// Empty: the figure is a value, never a text.
	const godot::String &text(const Figure & /*figure*/) const override { return text_; }
	double text_band_value(const Figure &figure) const override;

private:
	/// None: its figure reads the recorder, never a source.
	std::vector<godot::Ref<GubbinsSource>> sources_;
	godot::String text_;
};

} // namespace gubbins::capture
