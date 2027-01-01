#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <godot_cpp/classes/ref.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/figures/figure_hold.h"
#include "core/gubbins_host.h"
#include "core/gubbins_probes.h"
#include "core/logic/frame_totals.h"
#include "core/logic/rate_clock.h"

namespace gubbins {

/// Figures of the running game, each read over a window of time that its reader ends (`read`): a diagnosis ends one a
/// second, and a watch of an agent four a second.
///
/// A time is the mean over the window, never one frame's, so a single spike decides nothing: a part of the frame
/// (`frame.mean`, `process.last`) is the mean of every frame timed in the window, from the sampler's running totals, and
/// `fps` follows it; the GPU's and the render CPU's times and a source's millisecond rows are sampled four times a second
/// and meaned, an unmeasured sample counted apart. Any other figure (a percentile, a count, memory, a setting, a monitor)
/// is read at the window's end.
///
/// It holds what its figures need (`FigureHold`) only while it is held itself. All of it is the main thread's.
class WindowedFigures {
public:
	/// The probes it holds through, and the host whose budgets and labels the figures read. Both before the first figure.
	void set_probes(const godot::Ref<GubbinsProbes> &probes) { hold_.set_probes(probes); }
	void set_host(const godot::Ref<GubbinsHost> &host) { host_ = host; }
	const GubbinsHost &host() const { return *host_.ptr(); }

	/// The slot of the value `id`, or nothing where no value has that id. A slot stays until `clear`, or until each
	/// `resolve` of it had its `drop`. One that comes while this is held has no value until `hold` is called again.
	std::optional<std::uint32_t> resolve(std::string_view id);
	void drop(std::uint32_t slot);
	/// Lets go of everything and forgets every slot.
	void clear();
	/// One more than the last slot. A dropped one among them reads NAN.
	std::size_t size() const { return slots_.size(); }
	const std::string &id(std::uint32_t slot) const { return slots_[slot].id; }
	const Figure &figure(std::uint32_t slot) const { return slots_[slot].figure; }

	/// Takes what the slots need now and lets go of the rest. While it is held already, what both need stays held, and the
	/// window goes on.
	void hold();
	void release() { hold_.release(); }
	bool holding() const { return hold_.holding(); }
	const FigureHold &probes_held() const { return hold_; }

	/// Each frame while held: takes the samples of a mean at their own rate. Answers whether it took one.
	bool tick(std::int64_t now_usec);
	/// Writes the value of every slot over the window into `values` (NAN for one not measured), and starts the next one.
	void read(std::span<double> values);

	/// How a figure is read over a window.
	enum class Reading : std::uint8_t {
		AT_END, ///< Read once, at the window's end.
		FRAME_MEAN, ///< The mean of a part over the frames timed in the window.
		FRAMES_PER_SECOND, ///< From the window's mean frame.
		SAMPLED_MEAN, ///< Sampled at the frame rate of figures and meaned.
	};
	/// How `figure` is read: the one map, which a prompt that says how each figure was measured reads too.
	static Reading reading_of(const Figure &figure);

private:
	struct Slot {
		std::string id;
		Figure figure;
		Reading reading = Reading::AT_END;
		/// How many use it. 0 for one that the next new figure takes.
		std::int32_t users = 0;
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
