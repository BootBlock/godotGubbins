#pragma once

#include <memory>
#include <span>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/rid.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/figures/figure_family.h"
#include "core/gubbins_probes.h"

namespace gubbins {

class GubbinsHost;

/// What one reader of figures (a board, a diagnosis's live metrics) holds to read them, worked out from the figures
/// themselves: the sampler, the render-time probe of a viewport, the census of the tree, the sources whose rows the
/// figures read (shown while held), and a feed of each module family the figures belong to. The one place a reader's
/// probes are taken and let go, and its `FigureContext` built.
///
/// A reader declares its figures (`begin`, then `need` for each) and then `hold`s: what they need is taken, and what
/// they no longer need is let go, so a reader that declares again while it holds keeps what it still needs (the
/// sampler's history, a source left shown, a family's measurement: the old feeds stay held until the new are).
/// `release` lets everything go.
class FigureHold {
public:
	FigureHold() = default;
	~FigureHold();
	FigureHold(const FigureHold &) = delete;
	FigureHold &operator=(const FigureHold &) = delete;

	/// The probes it holds through: the game's shared set (taken at the first `hold`) unless a test gives its own,
	/// while it does not hold.
	void set_probes(const godot::Ref<GubbinsProbes> &probes);
	const godot::Ref<GubbinsProbes> &probes() const { return probes_; }

	/// Starts declaring the figures afresh: forgets what the last ones needed and puts their feeds aside. What it holds
	/// stays held until the next `hold` or `release`, its feeds with it, so a feed's own holds (the counters it reads,
	/// the cost scopes' recording) never drop to none between two declarations.
	void begin();
	/// Declares `figure`: what reading it needs, its source and, for a family's figure, its family's feed (made on its
	/// family's first figure, built through `host`, and told of the figure), which it answers (null for any other
	/// figure). A feed is read until the next `begin`, and lives until the `hold` or `release` after it.
	FigureFeed *need(const Figure &figure, const GubbinsHost &host);

	/// Holds what the declared figures need, the render time measured on `viewport` (none where it is not valid), and
	/// lets go of what they no longer need. Each feed is told it is held (`FigureFeed::set_held`) before the feeds
	/// put aside by `begin` are let go and dropped; a reader that did not hold restarts each feed, so a span it was not
	/// held for never counts.
	void hold(const godot::RID &viewport);
	/// Before `hold`, for a reader that keeps no pointer to a feed: a family whose figures are the same as before keeps its
	/// feed, with what it measured.
	void keep_same_feeds();
	/// Lets go of everything it holds, each feed told first.
	void release();
	bool holding() const { return holding_; }

	/// The sources the declared figures read, their own and their feeds', each once.
	const std::vector<godot::Ref<GubbinsSource>> &sources() const { return sources_; }
	/// The feeds of the declared figures' families.
	std::span<const std::unique_ptr<FigureFeed>> feeds() const { return feeds_; }
	/// The sampler while held, else null.
	const GubbinsSampler *sampler() const { return sampler_.ptr(); }
	/// What a read of the declared figures takes now.
	FigureContext context() const;

private:
	void hold_sampler(bool held);
	void hold_census(bool held);
	void hold_render_time(const godot::RID &viewport);
	/// Lets go of the feeds put aside and drops them.
	void drop_retiring();

	godot::Ref<GubbinsProbes> probes_;
	godot::Ref<GubbinsSampler> sampler_;
	godot::Ref<GubbinsCensus> census_;
	godot::RID render_time_viewport_;
	std::vector<godot::Ref<GubbinsSource>> sources_;
	/// The sources it holds shown: those of the last `hold`.
	std::vector<godot::Ref<GubbinsSource>> shown_;
	std::vector<std::unique_ptr<FigureFeed>> feeds_;
	/// The feeds a `begin` put aside while they were held: held until the next `hold` holds their successors, or the
	/// next `release`.
	std::vector<std::unique_ptr<FigureFeed>> retiring_;
	/// What was declared of the families, in order, and the same of the feeds put aside.
	struct Declared {
		const FigureFamily *family = nullptr;
		godot::StringName name;
		std::int32_t monitor = 0;
		bool operator==(const Declared &) const = default;
	};
	static std::vector<Declared> declared_of(const std::vector<Declared> &all, const FigureFamily *family);
	std::vector<Declared> declared_;
	std::vector<Declared> retiring_declared_;
	bool needs_sampler_ = false;
	bool needs_render_time_ = false;
	bool needs_census_ = false;
	bool holding_ = false;
};

} // namespace gubbins
