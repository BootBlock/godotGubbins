#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/figures/figure_family.h"
#include "core/gubbins_source.h"
#include "core/logic/bound_by.h"
#include "core/logic/frame_totals.h"

namespace gubbins {

class GubbinsHost;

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

/// The "Bound by" figures, Diagnose's family in the figure catalogue: the verdict (`bound_by`, a text) and each of its
/// causes (`bound_by.<cause>`, 1 while the last verdict names it, else 0). Registered while the diagnose module runs.
class BoundByFamily : public FigureFamily {
public:
	/// The root of its ids, reserved for Diagnose in `MODULE_FIGURE_FAMILIES`.
	static constexpr std::string_view ROOT = "bound_by";

	std::string_view root() const override { return ROOT; }
	std::optional<Figure> resolve(std::string_view id, const GubbinsHost &host) const override;
	void list_ids(godot::PackedStringArray &ids) const override;
	FamilyNeeds needs() const override { return { true, true }; }
	std::unique_ptr<FigureFeed> make_feed(const GubbinsHost &host) const override;
};

/// The one "Bound by" family the diagnose module registers.
const BoundByFamily &bound_by_family();

/// "Bound by" fed live, one a reader of its figures (a board's row, a diagnosis's metric), sampled at the reader's rate
/// of figures while it holds the sampler and the render-time probe. Each sample adds the means of the frames timed
/// since the last (from the sampler's running totals, so no frame costs it anything), the GPU's time of the measured
/// view and the value of each host row (a source's row declared inside a part of the frame,
/// `GubbinsRowSpec.frame_part`); once a window it judges against the host's budget, cap and memory pressure, keeps the
/// cause and its text, and starts the next window.
class BoundByFeed : public FigureFeed {
public:
	/// Collects the host rows of every registered source, their labels translated by `host`, and starts afresh.
	BoundByFeed(const BoundByFamily &family, const GubbinsHost &host);

	const std::vector<godot::Ref<GubbinsSource>> &sources() const override { return sources_; }
	/// Forgets the window and the verdict, so the next sample starts a window.
	void restart() override;
	/// Adds a sample at `now_usec` from `context` (its sampler and viewport), judging through `host` when the window is
	/// due.
	void sample(std::int64_t now_usec, const FigureContext &context, const GubbinsHost &host) override;

	/// A cause's 1 while the last verdict names it, else 0; NAN before the first verdict, and for the text.
	double value(const Figure &figure) const override;
	/// The last verdict's text ("Measuring" in the host's language before the first).
	const godot::String &text(const Figure &figure) const override;
	/// The last judged window's mean frame, which the verdict's colour is banded by; NAN before the first verdict.
	double text_band_value(const Figure &figure) const override;

	/// Holds the two counters of the video memory while it is held itself.
	void set_held(bool held) override;

private:
	/// Adds what the system says of the game's video memory to `pressure`, where the host said nothing of it.
	void add_video_memory(godot::Dictionary &pressure) const;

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
	/// The counters of the video memory, or none where the host gives its own answer or the module Counters does not run.
	std::unique_ptr<FigureFeed> video_feed_;
	Figure video_used_;
	Figure video_budget_;
	godot::String measuring_;
	godot::String text_;
	logic::BoundCause cause_ = logic::BoundCause::NONE;
	double frame_ms_ = 0.0;
	bool judged_ = false;
};

} // namespace gubbins
