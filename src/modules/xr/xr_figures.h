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
#include "modules/xr/logic/headset.h"

namespace gubbins::xr {

/// The xr module's family in the figure catalogue: `xr.<id>`, a figure of the headset's frames over the last second or
/// of its session, read once a second. Frames are recorded only while a reader holds one of them. A figure with no value
/// reads NAN ("unknown" to a rule), and `GubbinsXR` says why.
class XRFamily : public FigureFamily {
public:
	/// The root of its ids, reserved for the xr module in `MODULE_FIGURE_FAMILIES`.
	static constexpr std::string_view ROOT = "xr";

	std::string_view root() const override { return ROOT; }
	std::optional<Figure> resolve(std::string_view id, const GubbinsHost &host) const override;
	void list_ids(godot::PackedStringArray &ids) const override;
	FamilyNeeds needs() const override { return {}; }
	std::unique_ptr<FigureFeed> make_feed(const GubbinsHost &host) const override;
};

/// The one headset family the xr module registers.
const XRFamily &xr_family();

/// Appends the id of every figure, `xr.<member>`, in the order of `FigureId`, to `ids`.
void append_figure_ids(godot::PackedStringArray &ids);
/// The figure `id` names, or nothing for an id that is not a headset's.
std::optional<FigureId> figure_of(std::string_view id);

/// The headset figures of one reader: it holds the headset while its reader holds it, and its sample sums the last
/// second's frames once for every figure.
class XRFeed : public FigureFeed {
public:
	explicit XRFeed(const XRFamily &family) : FigureFeed(family) {}
	~XRFeed() override;

	const std::vector<godot::Ref<GubbinsSource>> &sources() const override { return sources_; }
	void restart() override { summary_ = FrameSummary(); }
	void set_held(bool held) override;
	void sample(std::int64_t now_usec, const FigureContext &context, const GubbinsHost &host) override;

	double value(const Figure &figure) const override;
	/// Empty: a headset's figure is a value, never a text.
	const godot::String &text(const Figure & /*figure*/) const override { return text_; }
	double text_band_value(const Figure &figure) const override;

private:
	/// None: its figures read the headset, never a source.
	std::vector<godot::Ref<GubbinsSource>> sources_;
	godot::String text_;
	FrameSummary summary_;
	bool held_ = false;
};

} // namespace gubbins::xr
