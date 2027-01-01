#include "modules/counters/counter_figures.h"

#include <array>
#include <limits>

#include "core/gubbins_host.h"
#include "core/text.h"
#include "modules/counters/counter_reader.h"

namespace gubbins::counters {

namespace {

using logic::ValueUnit;

constexpr double NOT_READ = std::numeric_limits<double>::quiet_NaN();

/// A counter's figure: its member id, its unit, its decimal places, and its label and tooltip.
struct CounterEntry {
	std::string_view member;
	ValueUnit unit;
	std::int32_t precision;
	std::string_view label;
	std::string_view tooltip;
};

/// Each counter's figure, in the order of `CounterId`.
constexpr std::array<CounterEntry, COUNTER_COUNT> COUNTERS{ {
		{ "process_cpu", ValueUnit::PERCENT, 1, "Process CPU",
				"The game's processor time as a share of the whole machine's (every logical processor), over the last "
				"second." },
		{ "machine_cpu", ValueUnit::PERCENT, 1, "Machine CPU",
				"The whole machine's processor use, by every process, over the last second." },
		{ "process_private", ValueUnit::BYTES, 1, "Process private memory",
				"The memory the game's process has committed for itself alone (its private bytes)." },
		{ "process_resident", ValueUnit::BYTES, 1, "Process resident memory",
				"The game's process's memory now in physical RAM (its working set)." },
		{ "gpu_load", ValueUnit::PERCENT, 1, "GPU load",
				"The load of the busiest engine of the graphics adapter the game renders with, by every process, over "
				"the last second." },
		{ "gpu_load_others", ValueUnit::PERCENT, 1, "GPU load, others",
				"The load that the other programs put on the graphics adapter the game renders with: that of the engine "
				"they use most, over the last second." },
		{ "video_memory_used", ValueUnit::BYTES, 1, "Video memory used",
				"The video memory the game's process uses on the graphics adapter it renders with." },
		{ "video_memory_budget", ValueUnit::BYTES, 1, "Video memory budget",
				"The video memory the system lets the game's process use on that adapter before it is under pressure." },
		{ "video_memory_total", ValueUnit::BYTES, 1, "Video memory total",
				"The dedicated video memory of the graphics adapter the game renders with." },
} };

std::string_view member_of(std::string_view id) {
	return in_family(id, CounterFamily::ROOT) && id.size() > CounterFamily::ROOT.size() + 1 ?
			id.substr(CounterFamily::ROOT.size() + 1) :
			std::string_view();
}

} // namespace

std::optional<Figure> CounterFamily::resolve(std::string_view id, const GubbinsHost &host) const {
	const std::optional<CounterId> counter = counter_of(id);
	if (!counter.has_value()) {
		return std::nullopt;
	}
	const CounterEntry &entry = COUNTERS[index_of(*counter)];
	Figure figure;
	figure.source = FigureSource::FAMILY;
	figure.family = this;
	figure.monitor = static_cast<std::int32_t>(*counter);
	figure.unit = entry.unit;
	figure.precision = entry.precision;
	figure.interval_usec = MACHINE_INTERVAL_USEC;
	figure.label = host.translate(string_of(entry.label));
	figure.tooltip = host.translate(string_of(entry.tooltip));
	return figure;
}

void CounterFamily::list_ids(godot::PackedStringArray &ids) const {
	append_counter_ids(ids);
}

std::unique_ptr<FigureFeed> CounterFamily::make_feed(const GubbinsHost & /*host*/) const {
	return std::make_unique<CounterFeed>(*this);
}

const CounterFamily &counter_family() {
	static const CounterFamily family;
	return family;
}

void append_counter_ids(godot::PackedStringArray &ids) {
	const godot::String prefix = string_of(CounterFamily::ROOT) + ".";
	for (const CounterEntry &entry : COUNTERS) {
		ids.push_back(prefix + string_of(entry.member));
	}
}

std::optional<CounterId> counter_of(std::string_view id) {
	const std::string_view member = member_of(id);
	if (member.empty()) {
		return std::nullopt;
	}
	for (std::size_t index = 0; index < COUNTERS.size(); ++index) {
		if (COUNTERS[index].member == member) {
			return static_cast<CounterId>(index);
		}
	}
	return std::nullopt;
}

CounterFeed::~CounterFeed() {
	set_held(false);
}

void CounterFeed::declare(const Figure &figure) {
	const CounterMask bit = mask_of(static_cast<CounterId>(figure.monitor));
	if ((declared_ & bit) != 0) {
		return;
	}
	declared_ |= bit;
	if (held_) {
		CounterReader::shared().hold(bit);
	}
}

void CounterFeed::set_held(bool held) {
	if (held == held_) {
		return;
	}
	held_ = held;
	if (held) {
		CounterReader::shared().hold(declared_);
	} else {
		CounterReader::shared().release(declared_);
	}
}

void CounterFeed::sample(std::int64_t now_usec, const FigureContext & /*context*/, const GubbinsHost & /*host*/) {
	if (held_) {
		CounterReader::shared().refresh(now_usec);
	}
}

double CounterFeed::value(const Figure &figure) const {
	if (!held_) {
		return NOT_READ;
	}
	const CounterValue &counter = CounterReader::shared().reading()[static_cast<CounterId>(figure.monitor)];
	return counter.available() ? counter.value : NOT_READ;
}

double CounterFeed::text_band_value(const Figure & /*figure*/) const {
	return NOT_READ;
}

} // namespace gubbins::counters
