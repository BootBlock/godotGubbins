#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/gubbins_source.h"
#include "core/logic/bound_by.h"
#include "core/logic/frame_totals.h"

namespace gubbins {

class GubbinsHost;
class GubbinsSampler;
struct FigureContext;

/// The text of `cause` as `bound` judged it: the part's mean against the frame's, the cap's rate, the memory left to
/// allocate or the card's memory's share in use, or the host row's own mean. Every template passes the host's
/// `translate`, so a game's catalogue and language hold. `cap_ms` and `cap_name` are the cap's interval and name,
/// `pressure` the host's `memory_pressure` and `host_label` the label of the host row the judgement named (`host_row`).
/// Built on each call, so it is called once a judgement.
godot::String describe_bound_by(const logic::BoundBy &bound, logic::BoundCause cause, double cap_ms,
		const godot::String &cap_name, const godot::Dictionary &pressure, const godot::String &host_label,
		const GubbinsHost &host);

/// Sets the shortfalls of `limits` from the host's `memory_pressure` (`system_shortfall`, `video_shortfall`; 0 where
/// absent).
void read_memory_pressure(const godot::Dictionary &pressure, logic::BoundByLimits &limits);

/// "Bound by" fed live: whoever shows or reads the verdict (a board's row, a diagnosis's metric) owns one and calls
/// `sample` at its row rate while it holds the sampler and the render-time probe. Each sample adds the means of the
/// frames timed since the last (from the sampler's running totals, so no frame costs it anything), the GPU's time of
/// the measured view and the value of each host row (a source's row declared inside a part of the frame,
/// `GubbinsRowSpec.frame_part`); once a window it judges against the host's budget, cap and memory pressure, keeps the
/// cause and its text, and starts the next window.
class BoundByFeed {
public:
	/// Collects the host rows of every registered source, their labels translated by `host`, and starts afresh.
	void build(const GubbinsHost &host);
	/// The sources whose rows it reads: its holder shows and polls them while it holds the feed.
	const std::vector<godot::Ref<GubbinsSource>> &sources() const { return sources_; }

	/// Forgets the window and the verdict, so the next sample starts a window: when its holder starts to hold it.
	void restart();

	/// Adds a sample at `now_usec` from `context` (its sampler and viewport), judging through `host` when the window is
	/// due. Answers true when it judged.
	bool sample(std::int64_t now_usec, const FigureContext &context, const GubbinsHost &host);

	/// Whether it has judged since its last restart.
	bool judged() const { return judged_; }
	/// The last verdict's cause (NONE before the first).
	logic::BoundCause cause() const { return cause_; }
	/// The last verdict's text ("Measuring" in the host's language before the first, once built).
	const godot::String &text() const { return text_; }
	/// The last judged window's mean frame, in milliseconds (0 before the first).
	double frame_ms() const { return frame_ms_; }

private:
	struct HostRow {
		godot::Ref<GubbinsSource> source;
		std::int32_t row = 0;
		godot::String label;
	};

	logic::BoundBy bound_;
	logic::FrameTotals mark_;
	bool marked_ = false;
	std::vector<HostRow> host_rows_;
	std::vector<godot::Ref<GubbinsSource>> sources_;
	/// One value a host row, written each sample in place.
	std::vector<double> host_values_;
	godot::String measuring_;
	godot::String text_;
	logic::BoundCause cause_ = logic::BoundCause::NONE;
	double frame_ms_ = 0.0;
	bool judged_ = false;
};

} // namespace gubbins
