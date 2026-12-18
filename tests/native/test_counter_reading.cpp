// Pins the counters' reading, their holds and the first rate dropped. The regressions each catches: a counter let go
// by one reader while another still holds it no longer read (or one never let go read for ever); a hold that began not
// told to the next read, or told twice; a rate's first reading after its hold began shown (its span began before the
// hold); a reading that failed taken as that first reading, so the real first is shown; a counter that is no rate
// dropped; a value that is not finite shown as a number; and a reason or the platform's status lost as a reading
// passes from the worker to the main thread.
#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <string_view>

#include "core/logic/worker_reading.h"
#include "modules/counters/logic/counter_reading.h"

using gubbins::counters::ALL_COUNTERS;
using gubbins::counters::CounterId;
using gubbins::counters::CounterMask;
using gubbins::counters::CounterReading;
using gubbins::counters::CounterReason;
using gubbins::counters::HoldMask;
using gubbins::counters::mask_of;
using gubbins::counters::RateDiscard;
using gubbins::counters::reason_key;
using gubbins::counters::REASON_COUNT;

namespace {

constexpr CounterMask CPU = mask_of(CounterId::PROCESS_CPU);
constexpr CounterMask PRIVATE = mask_of(CounterId::PROCESS_PRIVATE);
constexpr CounterMask GPU = mask_of(CounterId::GPU_LOAD);

} // namespace

TEST_CASE("a counter is held while any reader holds it") {
	HoldMask holds;
	CHECK(holds.held() == 0);
	holds.hold(CPU | PRIVATE);
	holds.hold(CPU);
	CHECK(holds.held() == (CPU | PRIVATE));
	holds.release(CPU);
	CHECK(holds.held() == (CPU | PRIVATE)); // the second reader still holds it
	holds.release(CPU | PRIVATE);
	CHECK(holds.held() == 0);
	holds.release(CPU); // let go once too often: stays not held, and a later hold is counted afresh
	holds.hold(CPU);
	holds.release(CPU);
	CHECK(holds.held() == 0);
}

TEST_CASE("a hold that begins is told to the next read once") {
	HoldMask holds;
	holds.hold(CPU);
	CHECK(holds.begun() == CPU);
	holds.hold(CPU | GPU); // the processor's hold goes on; the GPU's begins
	CHECK(holds.take_begun() == (CPU | GPU));
	CHECK(holds.take_begun() == 0);
	holds.release(CPU);
	holds.hold(CPU); // still held by the second hold: no new beginning
	CHECK(holds.take_begun() == 0);
	holds.release(CPU);
	holds.release(CPU);
	holds.hold(CPU); // let go by every reader, then held again: it begins afresh
	CHECK(holds.take_begun() == CPU);
	holds.hold(PRIVATE);
	holds.release(PRIVATE); // began and ended before any read: nothing to start afresh
	CHECK(holds.take_begun() == 0);
}

TEST_CASE("a rate's first reading after its hold begins is never shown") {
	RateDiscard discard;
	discard.restart(CPU | GPU | PRIVATE);
	CHECK(discard.pending() == (CPU | GPU)); // private bytes are no rate
	CounterReading reading;
	reading.set(CounterId::PROCESS_CPU, 40.0);
	reading.set(CounterId::PROCESS_PRIVATE, 1'000.0);
	reading.fail(CounterId::GPU_LOAD, CounterReason::CALL_FAILED, 7);
	discard.apply(CPU | GPU | PRIVATE, reading);
	CHECK(reading[CounterId::PROCESS_CPU].reason == CounterReason::NOT_READ_YET);
	CHECK(std::isnan(reading[CounterId::PROCESS_CPU].value));
	CHECK(reading[CounterId::PROCESS_PRIVATE].available());
	// A failed reading started no span: it keeps its reason, and the next reading is still the first.
	CHECK(reading[CounterId::GPU_LOAD].reason == CounterReason::CALL_FAILED);
	CHECK(reading[CounterId::GPU_LOAD].status == 7);
	CHECK(discard.pending() == GPU);

	reading.set(CounterId::PROCESS_CPU, 41.0);
	reading.set(CounterId::GPU_LOAD, 12.0);
	discard.apply(CPU | GPU, reading);
	CHECK(reading[CounterId::PROCESS_CPU].value == doctest::Approx(41.0)); // the second is shown
	CHECK(reading[CounterId::GPU_LOAD].reason == CounterReason::NOT_READ_YET);
	CHECK(discard.pending() == 0);
}

TEST_CASE("a rate not read this time stays pending, and one whose first had no span counts as that first") {
	RateDiscard discard;
	discard.restart(CPU | GPU);
	CounterReading reading;
	reading.set(CounterId::PROCESS_CPU, 40.0);
	discard.apply(CPU, reading); // the GPU was not read
	CHECK(discard.pending() == GPU);
	reading.fail(CounterId::GPU_LOAD, CounterReason::NOT_READ_YET); // the platform's own first: no span yet
	discard.apply(GPU, reading);
	CHECK(discard.pending() == 0);
}

TEST_CASE("a value that is not finite is no value") {
	CounterReading reading;
	reading.set(CounterId::MACHINE_CPU, std::numeric_limits<double>::infinity());
	CHECK(reading[CounterId::MACHINE_CPU].reason == CounterReason::PARSE_FAILED);
	reading.set(CounterId::MACHINE_CPU, 5.0);
	CHECK(reading[CounterId::MACHINE_CPU].available());
	reading.forget(ALL_COUNTERS);
	CHECK(reading[CounterId::MACHINE_CPU].reason == CounterReason::NOT_READ_YET);
	CHECK(std::isnan(reading[CounterId::MACHINE_CPU].value));
}

TEST_CASE("every reason has a text, which never names a path, and only a failed call carries a status") {
	CHECK(reason_key(CounterReason::AVAILABLE).empty());
	for (std::size_t index = 1; index < REASON_COUNT; ++index) {
		const auto reason = static_cast<CounterReason>(index);
		CHECK_FALSE(reason_key(reason).empty());
		CHECK(reason_key(reason).find('/') == std::string_view::npos);
		const bool has_status = reason_key(reason).find("{status}") != std::string_view::npos;
		CHECK(has_status == (reason == CounterReason::CALL_FAILED));
	}
}

namespace {

struct FailingRead {
	void operator()(CounterReading &reading) const {
		reading.fail(CounterId::GPU_LOAD, CounterReason::NO_ADAPTER_MATCH);
		reading.fail(CounterId::MACHINE_CPU, CounterReason::CALL_FAILED, -2'147'481'648);
		reading.set(CounterId::PROCESS_RESIDENT, 4'096.0);
		reading.taken_at_usec = 1;
	}
};

} // namespace

TEST_CASE("reasons and statuses survive the handover from the worker") {
	gubbins::logic::WorkerReading<CounterReading, FailingRead> reader(1'000'000, FailingRead{});
	REQUIRE(reader.ask());
	reader.wait_finished();
	REQUIRE(reader.claim());
	const CounterReading &reading = reader.in_force();
	CHECK(reading[CounterId::GPU_LOAD].reason == CounterReason::NO_ADAPTER_MATCH);
	CHECK(reading[CounterId::MACHINE_CPU].reason == CounterReason::CALL_FAILED);
	CHECK(reading[CounterId::MACHINE_CPU].status == -2'147'481'648);
	CHECK(reading[CounterId::PROCESS_RESIDENT].value == doctest::Approx(4'096.0));
	CHECK(reading[CounterId::PROCESS_CPU].reason == CounterReason::NOT_READ_YET); // never read
	CHECK(reading.taken_at_usec == 1);
}
