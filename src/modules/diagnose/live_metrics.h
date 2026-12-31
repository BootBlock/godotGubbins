#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <godot_cpp/classes/ref.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/figures/figure_hold.h"
#include "core/gubbins_probes.h"
#include "core/logic/frame_totals.h"
#include "core/logic/rate_clock.h"
#include "modules/diagnose/metric_feed.h"

namespace gubbins {

class GubbinsHost;

/// The metrics of the running game, from the figure catalogue (the one authority a row and a rule both read): every
/// figure id a layout can name (with `bound_by.<cause>`, `budget.<figure>` and the project's custom monitors), each
/// read the way a rule needs it.
///
/// A time is the mean over the diagnose window, never one frame's, so a single spike never fires a rule: a part of the
/// frame (`frame.mean`, `process.last`) is the mean of every frame timed in the window, from the sampler's running
/// totals, and `fps` follows it; the GPU's and the render CPU's times and a source's millisecond rows are sampled four
/// times a second and meaned, an unmeasured sample counted apart. Any other figure (a percentile, a count, memory, a
/// setting, a monitor) is read at the window's end.
///
/// It holds what its figures need (`FigureHold`: the sampler, the main view's render-time probe, the census of the
/// tree, the sources it reads and the feed of each module family, such as "Bound by") only while its diagnosis is
/// held.
class LiveMetrics : public MetricFeed {
public:
	/// The probes it holds through, and the host whose budgets and labels the figures read (`set_probes`, `set_host`
	/// before the rules compile).
	void set_probes(const godot::Ref<GubbinsProbes> &probes) { hold_.set_probes(probes); }
	void set_host(const godot::Ref<GubbinsHost> &host) { host_ = host; }

	std::optional<std::uint32_t> resolve(std::string_view id) override;
	void clear_slots() override;
	std::size_t slot_count() const override { return slots_.size(); }
	std::string slot_id(std::uint32_t slot) const override { return slots_[slot].id; }
	void hold(bool held) override;
	void tick(std::int64_t now_usec) override;
	void read(std::span<double> values, std::int64_t now_usec) override;
	/// The last verdict of the "Bound by" feed its figures hold (a rule that reads `bound_by.<cause>`), or empty where
	/// they hold none or it has not judged yet.
	godot::String verdict() const override;
	/// The places that the feeds of the figures `ids` name, each feed once.
	godot::PackedStringArray places(const godot::PackedStringArray &ids) const override;

	/// How a metric is read over a window.
	enum class Reading : std::uint8_t {
		AT_END, ///< Read once, at the window's end.
		FRAME_MEAN, ///< The mean of a part over the frames timed in the window.
		FRAMES_PER_SECOND, ///< From the window's mean frame.
		SAMPLED_MEAN, ///< Sampled at the frame rate of figures and meaned.
	};
	/// How `figure` is read as a metric: the one map, which a prompt that says how each figure was measured reads too.
	static Reading reading_of(const Figure &figure);

private:

	struct Slot {
		std::string id;
		Figure figure;
		Reading reading = Reading::AT_END;
		double sum = 0.0;
		std::int64_t samples = 0;
	};

	void start_window();

	godot::Ref<GubbinsHost> host_;
	FigureHold hold_;
	std::vector<Slot> slots_;
	logic::FrameTotals mark_;
	logic::RateClock sample_clock_{ FRAME_INTERVAL_USEC };
};

} // namespace gubbins
