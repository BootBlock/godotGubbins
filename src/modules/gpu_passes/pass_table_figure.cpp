#include "modules/gpu_passes/pass_table_figure.h"

#include <algorithm>
#include <cstddef>
#include <limits>

#include "core/gubbins_host.h"
#include "core/text.h"
#include "modules/gpu_passes/gubbins_gpu_pass_result.h"
#include "modules/gpu_passes/pass_meter.h"

namespace gubbins::gpu_passes {

namespace {

constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();
/// The table's lines: its headings, its rows and its note.
constexpr std::int32_t TABLE_ROWS = 14;
constexpr std::int32_t TABLE_LINES = TABLE_ROWS + 2;
constexpr std::int32_t TABLE_COLUMNS = 3;
static_assert(TABLE_COLUMNS <= static_cast<std::int32_t>(FigureTable::MAX_COLUMNS));

} // namespace

std::optional<Figure> PassTableFamily::resolve(std::string_view id, const GubbinsHost &host) const {
	if (id != ROOT) {
		return std::nullopt;
	}
	Figure figure;
	figure.kind = FigureKind::TABLE;
	figure.source = FigureSource::FAMILY;
	figure.family = this;
	figure.interval_usec = FRAME_INTERVAL_USEC;
	figure.table_lines = TABLE_LINES;
	figure.table_columns = TABLE_COLUMNS;
	figure.label = host.translate("GPU passes");
	figure.tooltip = host.translate(
			"The passes that take the most GPU time in total over the last 1,200 frames. The mean is of the frames in "
			"which the pass runs. A pass that runs inside another one counts in both.");
	return figure;
}

void PassTableFamily::list_ids(godot::PackedStringArray &ids) const {
	ids.push_back(string_of(ROOT));
}

std::unique_ptr<FigureFeed> PassTableFamily::make_feed(const GubbinsHost &host) const {
	return std::make_unique<PassTableFeed>(*this, host);
}

const PassTableFamily &pass_table_family() {
	static const PassTableFamily family;
	return family;
}

PassTableFeed::PassTableFeed(const PassTableFamily &family, const GubbinsHost &host) : PassMeterFeed(family) {
	table_.name_heading = host.translate("GPU pass");
	table_.columns = {
		{ host.translate("Mean"), logic::ValueUnit::MILLISECONDS, PASS_MS_PRECISION },
		{ host.translate("95 %"), logic::ValueUnit::MILLISECONDS, PASS_MS_PRECISION },
		{ host.translate("Share"), logic::ValueUnit::PERCENT, 1 },
	};
	table_.rows.reserve(static_cast<std::size_t>(TABLE_ROWS));
}

void PassTableFeed::sample(
		std::int64_t /*now_usec*/, const FigureContext & /*context*/, const GubbinsHost &host) {
	if (!held()) {
		return;
	}
	const PassMeter &meter = PassMeter::shared();
	const PassWindow &window = meter.window();
	costs_.clear();
	for (PassId pass = 0; pass < window.passes(); ++pass) {
		if (!meter.table().passes()[pass].timed || window.ran(pass) == 0) {
			continue;
		}
		// A pass whose time was never known still ran: it stands last, with no figure.
		costs_.push_back({ pass, window.total_ms(pass).value_or(-1.0) });
	}
	const std::size_t shown = std::min(costs_.size(), static_cast<std::size_t>(TABLE_ROWS));
	std::partial_sort(costs_.begin(), costs_.begin() + static_cast<std::ptrdiff_t>(shown), costs_.end(),
			[](const Cost &a, const Cost &b) { return a.total_ms != b.total_ms ? a.total_ms > b.total_ms : a.pass < b.pass; });
	table_.rows.resize(shown);
	for (std::size_t index = 0; index < shown; ++index) {
		const PassId pass = costs_[index].pass;
		FigureTable::Row &row = table_.rows[index];
		row.name = meter.paths()[pass];
		row.values = { window.mean_ms(pass).value_or(NOT_MEASURED), window.percentile_ms(pass, 0.95).value_or(NOT_MEASURED),
			window.share_percent(pass).value_or(NOT_MEASURED), NOT_MEASURED };
	}
	const GubbinsGpuPassResult::Reason reason = meter.reason();
	if (reason == GubbinsGpuPassResult::REASON_NO_FRAMES) {
		table_.note = host.translate("The first GPU times come in a few frames.");
	} else if (reason != GubbinsGpuPassResult::REASON_AVAILABLE) {
		table_.note = GubbinsGpuPassResult::reason_text(reason);
	} else if (!meter.has_renderer_marks()) {
		table_.note = GubbinsGpuPassResult::reason_text(GubbinsGpuPassResult::REASON_NO_RENDERER_MARKS);
	} else {
		table_.note = godot::String();
	}
}

} // namespace gubbins::gpu_passes
