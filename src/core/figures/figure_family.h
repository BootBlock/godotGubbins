#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/figures/figure_table.h"
#include "core/gubbins_source.h"

namespace gubbins {

class GubbinsHost;

/// One reader's live state of a module's family of figures (a board's or a diagnosis's "Bound by" verdict): what the
/// family's figures are read from. Its reader makes it through `FigureHold`, which holds what `FigureFamily::needs`
/// names while it reads; the reader samples it at its own rate of figures and reads its figures through
/// `read_figure`.
class FigureFeed {
public:
	explicit FigureFeed(const FigureFamily &family) : family_(&family) {}
	virtual ~FigureFeed() = default;
	FigureFeed(const FigureFeed &) = delete;
	FigureFeed &operator=(const FigureFeed &) = delete;

	/// The family it feeds.
	const FigureFamily &family() const { return *family_; }

	/// The sources whose rows it reads: its reader shows and polls them while it holds the feed.
	virtual const std::vector<godot::Ref<GubbinsSource>> &sources() const = 0;
	/// Forgets what it gathered, so a span its reader did not hold it for never counts.
	virtual void restart() = 0;
	/// Told of each figure of its family its reader declares (`FigureHold::need`), before the reader holds it, so a
	/// feed that measures each figure on its own (a machine counter) measures only those read. Nothing by default.
	virtual void declare(const Figure & /*figure*/) {}
	/// Told when its reader starts and stops holding what its figures need (`FigureHold::hold`, `release`), so a feed
	/// that keeps a measurement of its own on (the cost scopes' recording) keeps it on only while it is read. A feed let
	/// go while held lets go of what it holds itself. Nothing by default.
	virtual void set_held(bool /*held*/) {}
	/// Takes a sample at `now_usec` from `context` (its reader's sampler and viewport, and the sources polled just
	/// before), judging through `host` where it judges.
	virtual void sample(std::int64_t now_usec, const FigureContext &context, const GubbinsHost &host) = 0;

	/// The value of `figure`, one of the family's, now: NAN where it has none yet (and for a text figure).
	virtual double value(const Figure &figure) const = 0;
	/// The text of `figure`, a text figure of the family, now.
	virtual const godot::String &text(const Figure &figure) const = 0;
	/// The value a text figure's colour is banded by against its budget, or NAN while it has none (shown muted).
	virtual double text_band_value(const Figure &figure) const = 0;
	/// What `figure`, a table of the family, shows now; null for any other figure.
	virtual const FigureTable *table(const Figure & /*figure*/) const { return nullptr; }
	/// Adds a line, in the language of `host`, for each place in the project that `figures`, some of the family's, come
	/// from, the greatest first, for a finding that rests on them. None by default.
	virtual void add_places(std::span<const Figure *const> /*figures*/, godot::PackedStringArray & /*places*/,
			const GubbinsHost & /*host*/) const {}

private:
	const FigureFamily *family_;
};

/// What reading a family's figures holds besides the figures' own needs.
struct FamilyNeeds {
	bool sampler = false;
	bool render_time = false;
};

/// A family of figures a module adds to the catalogue while it runs: every id at its root (`<root>`, and
/// `<root>.<member>`), resolved, listed and fed by the module. The module registers it as it starts
/// (`register_figure_family`), under a root the catalogue reserves for it (`MODULE_FIGURE_FAMILIES`), so a layout that
/// names one of its figures loads quietly without it where the module does not run.
class FigureFamily {
public:
	virtual ~FigureFamily() = default;

	/// The id at the family's root.
	virtual std::string_view root() const = 0;
	/// The figure `id` names (an id at the root), its text translated by `host`, or nothing for a member the family
	/// does not have. The figure's source is `FigureSource::FAMILY` and its family this one.
	virtual std::optional<Figure> resolve(std::string_view id, const GubbinsHost &host) const = 0;
	/// Appends every id of the family to `ids`.
	virtual void list_ids(godot::PackedStringArray &ids) const = 0;
	/// What a reader of the family's figures holds for its feed.
	virtual FamilyNeeds needs() const = 0;
	/// A feed of the family for one reader, built through `host` (its labels, the sources it reads), started afresh.
	virtual std::unique_ptr<FigureFeed> make_feed(const GubbinsHost &host) const = 0;
};

} // namespace gubbins
