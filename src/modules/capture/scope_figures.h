#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "core/figures/figure_family.h"
#include "core/gubbins_source.h"

namespace gubbins::capture {

/// The cost scopes' figures, the capture module's family in the figure catalogue: `scope.<name>`, a scope's time a
/// frame (ms, every thread together), `scope.<name>.own`, its time a frame on the main thread less that of the scopes
/// nested in it (NAN where it ran only on other threads), and `scope.<name>.calls`, its calls a frame, each the mean of
/// the last `GubbinsSampler.WINDOW_FRAMES` frames recorded; `.active`, the mean time of those frames that ran it, and `.worst`,
/// its longest time in one of them; and its notes over the same frames: `.unseen`, the percent of its
/// calls made for an object out of sight; `.unchanged`, the percent that ended with the result they had last time;
/// `.elements`, the mean elements a call; and `.scaling`, how its time grows with them (`ScalingFit`, over its last calls).
/// A note figure reads NAN while no call noted what it reads, and every figure of a scope that has never begun does.
/// Naming one changes nothing: no name is interned and nothing is watched for it. Reading one holds the recording and
/// watches its scope (`ScopeFeed`), so a board or a rule that shows one turns scopes on, and the last to let go turns
/// them off. A name ending in one of those suffixes reads as that figure of the name before it.
class ScopeFamily : public FigureFamily {
public:
	/// The root of its ids, reserved for the capture module in `MODULE_FIGURE_FAMILIES`.
	static constexpr std::string_view ROOT = "scope";

	std::string_view root() const override { return ROOT; }
	std::optional<Figure> resolve(std::string_view id, const GubbinsHost &host) const override;
	void list_ids(godot::PackedStringArray &ids) const override;
	FamilyNeeds needs() const override { return {}; }
	std::unique_ptr<FigureFeed> make_feed(const GubbinsHost &host) const override;
};

/// The one scope family the capture module registers.
const ScopeFamily &scope_family();

/// The scope figures of one reader: while its reader holds it, it holds the recording and watches the scopes of the
/// figures declared, their notes only where a note figure is, and it reads each figure from the recording's windows. Nothing is gathered of its own, so a sample costs nothing.
class ScopeFeed : public FigureFeed {
public:
	explicit ScopeFeed(const ScopeFamily &family) : FigureFeed(family) {}
	~ScopeFeed() override;

	const std::vector<godot::Ref<GubbinsSource>> &sources() const override { return sources_; }
	void restart() override {}
	void declare(const Figure &figure) override;
	void set_held(bool held) override;
	void sample(std::int64_t /*now_usec*/, const FigureContext & /*context*/, const GubbinsHost & /*host*/) override {}

	/// The scope's figure over the recording's windows; NAN before a frame is recorded, or while it is unknown.
	double value(const Figure &figure) const override;
	/// Empty: a scope figure is a value, never a text.
	const godot::String &text(const Figure & /*figure*/) const override { return text_; }
	double text_band_value(const Figure &figure) const override;

private:
	/// None: its figures read the recording, never a source.
	std::vector<godot::Ref<GubbinsSource>> sources_;
	godot::String text_;
	/// A scope it watches while held, with its notes or without, once each.
	struct Watch {
		godot::StringName name;
		bool with_notes = false;
	};
	std::vector<Watch> watches_;
	bool held_ = false;
};

} // namespace gubbins::capture
