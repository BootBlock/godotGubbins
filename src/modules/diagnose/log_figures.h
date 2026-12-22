#pragma once

#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/figures/figure_family.h"
#include "core/gubbins_source.h"
#include "core/logic/frame_totals.h"

namespace gubbins {

/// The figures of what the game prints, a family of Diagnose in the figure catalogue: `log.per_frame` and
/// `log.per_second`, the messages printed, with no error and no warning. Registered while the diagnose module runs.
class LogFamily : public FigureFamily {
public:
	/// The root of its ids, reserved for Diagnose in `MODULE_FIGURE_FAMILIES`.
	static constexpr std::string_view ROOT = "log";

	std::string_view root() const override { return ROOT; }
	std::optional<Figure> resolve(std::string_view id, const GubbinsHost &host) const override;
	void list_ids(godot::PackedStringArray &ids) const override;
	FamilyNeeds needs() const override { return { true, false }; }
	std::unique_ptr<FigureFeed> make_feed(const GubbinsHost &host) const override;
};

/// The one log family the diagnose module registers.
const LogFamily &log_family();

/// The log figures of one reader: while its reader holds it, it holds the count of messages (`LogMeter`), and it takes
/// the messages of each second.
class LogFeed : public FigureFeed {
public:
	explicit LogFeed(const LogFamily &family) : FigureFeed(family) {}
	~LogFeed() override;

	const std::vector<godot::Ref<GubbinsSource>> &sources() const override { return sources_; }
	void restart() override;
	void set_held(bool held) override;
	void sample(std::int64_t now_usec, const FigureContext &context, const GubbinsHost &host) override;

	/// The figure over the last whole second; NAN before the first.
	double value(const Figure &figure) const override;
	/// Empty: a log figure is a value, never a text.
	const godot::String &text(const Figure & /*figure*/) const override { return text_; }
	double text_band_value(const Figure & /*figure*/) const override { return NOT_MEASURED; }
	/// The scripts that print the most, each with its line and its share of the messages.
	void add_places(godot::PackedStringArray &places, const GubbinsHost &host) const override;

private:
	static constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();

	/// None: its figures read the count, never a source.
	std::vector<godot::Ref<GubbinsSource>> sources_;
	godot::String text_;
	bool held_ = false;
	/// The start of the second under way: when, how many messages there were, and the frames then. -1 before one.
	std::int64_t since_usec_ = -1;
	std::int64_t since_messages_ = 0;
	logic::FrameTotals since_frames_;
	double per_frame_ = NOT_MEASURED;
	double per_second_ = NOT_MEASURED;
};

} // namespace gubbins
