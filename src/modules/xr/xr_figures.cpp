#include "modules/xr/xr_figures.h"

#include <array>
#include <limits>

#include "core/gubbins_host.h"
#include "core/text.h"
#include "modules/xr/gubbins_xr_frame_wrapper.h"

namespace gubbins::xr {

namespace {

using logic::ValueUnit;

constexpr double NOT_READ = std::numeric_limits<double>::quiet_NaN();

/// A figure's member id, its unit, its decimal places, whether more of it is worse, and its label and tooltip.
struct FigureEntry {
	std::string_view member;
	ValueUnit unit;
	std::int32_t precision;
	bool higher_is_worse;
	std::string_view label;
	std::string_view tooltip;
};

/// Each figure, in the order of `FigureId`.
constexpr std::array<FigureEntry, FIGURE_COUNT> FIGURES{ {
		{ "wait", ValueUnit::MILLISECONDS, 2, false, "Headset wait",
				"The main thread's mean wait for the headset's runtime (xrWaitFrame), with the engine's short update of "
				"the head's pose, over the last second." },
		{ "render_submit", ValueUnit::MILLISECONDS, 2, true, "Headset submit",
				"The render thread's mean time from the start of a headset frame to its submission, over the last "
				"second." },
		{ "period", ValueUnit::MILLISECONDS, 2, true, "Headset period",
				"The mean time the runtime predicts between two frames, over the last second. A runtime may hold the game "
				"to half the refresh rate." },
		{ "refresh", ValueUnit::NONE, 1, false, "Headset refresh (Hz)",
				"The refresh rate the runtime reports, in hertz." },
		{ "interval", ValueUnit::MILLISECONDS, 2, true, "Headset interval",
				"The time between two refreshes of the headset: the frame's budget." },
		{ "lead", ValueUnit::MILLISECONDS, 2, true, "Headset lead",
				"The mean time from the runtime's release of a frame to the moment it predicts the frame is shown, over "
				"the last second." },
		{ "late_frames", ValueUnit::COUNT, 0, true, "Late headset frames",
				"The frames in the last second that came at least one refresh late, so the runtime showed an older frame "
				"again." },
		{ "late_refreshes", ValueUnit::COUNT, 0, true, "Missed headset refreshes",
				"The refreshes in the last second that had no new frame." },
		{ "should_render", ValueUnit::NONE, 0, false, "Headset shows the game",
				"1 where the runtime asks the game to draw, else 0." },
} };

} // namespace

std::optional<Figure> XRFamily::resolve(std::string_view id, const GubbinsHost &host) const {
	const std::optional<FigureId> named = figure_of(id);
	if (!named.has_value()) {
		return std::nullopt;
	}
	const FigureEntry &entry = FIGURES[static_cast<std::size_t>(*named)];
	Figure figure;
	figure.source = FigureSource::FAMILY;
	figure.family = this;
	figure.monitor = static_cast<std::int32_t>(*named);
	figure.unit = entry.unit;
	figure.precision = entry.precision;
	figure.higher_is_worse = entry.higher_is_worse;
	figure.interval_usec = Headset::SPAN_USEC;
	figure.label = host.translate(string_of(entry.label));
	figure.tooltip = host.translate(string_of(entry.tooltip));
	return figure;
}

void XRFamily::list_ids(godot::PackedStringArray &ids) const {
	append_figure_ids(ids);
}

std::unique_ptr<FigureFeed> XRFamily::make_feed(const GubbinsHost & /*host*/) const {
	return std::make_unique<XRFeed>(*this);
}

const XRFamily &xr_family() {
	static const XRFamily family;
	return family;
}

void append_figure_ids(godot::PackedStringArray &ids) {
	const godot::String prefix = string_of(XRFamily::ROOT) + ".";
	for (const FigureEntry &entry : FIGURES) {
		ids.push_back(prefix + string_of(entry.member));
	}
}

std::optional<FigureId> figure_of(std::string_view id) {
	constexpr std::size_t PREFIX = XRFamily::ROOT.size() + 1;
	if (!in_family(id, XRFamily::ROOT) || id.size() <= PREFIX) {
		return std::nullopt;
	}
	const std::string_view member = id.substr(PREFIX);
	for (std::size_t index = 0; index < FIGURES.size(); ++index) {
		if (FIGURES[index].member == member) {
			return static_cast<FigureId>(index);
		}
	}
	return std::nullopt;
}

XRFeed::~XRFeed() {
	set_held(false);
}

void XRFeed::set_held(bool held) {
	if (held == held_) {
		return;
	}
	held_ = held;
	summary_ = FrameSummary();
	if (held) {
		GubbinsXRFrameWrapper::headset().hold();
	} else {
		GubbinsXRFrameWrapper::headset().release();
	}
}

void XRFeed::sample(std::int64_t now_usec, const FigureContext & /*context*/, const GubbinsHost & /*host*/) {
	if (held_) {
		summary_ = GubbinsXRFrameWrapper::headset().summarise(now_usec);
	}
}

double XRFeed::value(const Figure &figure) const {
	return held_ ? GubbinsXRFrameWrapper::headset().read(static_cast<FigureId>(figure.monitor), summary_).value : NOT_READ;
}

double XRFeed::text_band_value(const Figure & /*figure*/) const {
	return NOT_READ;
}

} // namespace gubbins::xr
