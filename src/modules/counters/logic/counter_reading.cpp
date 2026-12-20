#include "modules/counters/logic/counter_reading.h"

#include <cmath>

namespace gubbins::counters {

namespace {

/// The text of each reason, in the order of `CounterReason`.
constexpr std::array<std::string_view, REASON_COUNT> REASON_KEYS{
	"",
	"Not read yet: it is read once a second while it is shown.",
	"This platform has no reader of it in this build.",
	"The counters module is switched off.",
	"A system library it is read through did not load.",
	"The system does not offer the interface it is read through.",
	"The system has no such counter.",
	"A call of the platform failed (status {status}).",
	"No one graphics adapter of the system's can be told to be the one the game renders with.",
	"The game renders with no graphics adapter (it runs headless).",
	"The graphics driver gives no such figure.",
	"No one graphics device of the system's can be told to be the one the game renders with.",
	"A file of the system's that holds it could not be read.",
	"A file of the system's that holds it was not in the form expected.",
	"This platform has no such measure.",
};

} // namespace

std::string_view reason_key(CounterReason reason) {
	const auto index = static_cast<std::size_t>(reason);
	return index < REASON_KEYS.size() ? REASON_KEYS[index] : std::string_view();
}

void CounterReading::set(CounterId id, double value) {
	if (!std::isfinite(value)) {
		fail(id, CounterReason::PARSE_FAILED);
		return;
	}
	values[index_of(id)] = CounterValue{ value, CounterReason::AVAILABLE, 0 };
}

void CounterReading::fail(CounterId id, CounterReason reason, std::int64_t status) {
	values[index_of(id)] = CounterValue{ std::numeric_limits<double>::quiet_NaN(), reason, status };
}

void CounterReading::fail_all(CounterMask mask, CounterReason reason, std::int64_t status) {
	for (std::size_t index = 0; index < COUNTER_COUNT; ++index) {
		if ((mask & mask_of(static_cast<CounterId>(index))) != 0) {
			fail(static_cast<CounterId>(index), reason, status);
		}
	}
}

void HoldMask::hold(CounterMask mask) {
	for (std::size_t index = 0; index < COUNTER_COUNT; ++index) {
		const CounterMask bit = mask_of(static_cast<CounterId>(index));
		if ((mask & bit) == 0) {
			continue;
		}
		if (counts_[index]++ == 0) {
			held_ |= bit;
			begun_ |= bit;
		}
	}
}

void HoldMask::release(CounterMask mask) {
	for (std::size_t index = 0; index < COUNTER_COUNT; ++index) {
		const CounterMask bit = mask_of(static_cast<CounterId>(index));
		if ((mask & bit) == 0 || counts_[index] == 0) {
			continue;
		}
		if (--counts_[index] == 0) {
			held_ &= ~bit;
			begun_ &= ~bit;
		}
	}
}

CounterMask HoldMask::take_begun() {
	const CounterMask begun = begun_;
	begun_ = 0;
	return begun;
}

void RateDiscard::apply(CounterMask read, CounterReading &reading) {
	const CounterMask due = pending_ & read;
	for (std::size_t index = 0; index < COUNTER_COUNT; ++index) {
		const auto id = static_cast<CounterId>(index);
		if ((due & mask_of(id)) == 0) {
			continue;
		}
		const CounterReason reason = reading[id].reason;
		if (reason == CounterReason::AVAILABLE || reason == CounterReason::NOT_READ_YET) {
			reading.fail(id, CounterReason::NOT_READ_YET);
			pending_ &= ~mask_of(id);
		}
	}
}

} // namespace gubbins::counters
