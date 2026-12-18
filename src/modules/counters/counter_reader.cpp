#include "modules/counters/counter_reader.h"

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/variant/char_string.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/figures/figure_catalogue.h"

namespace gubbins::counters {

namespace {

std::int64_t ticks_usec() {
	return static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec());
}

} // namespace

CounterReader::CounterReader() : worker_(MACHINE_INTERVAL_USEC, Read{ this }) {}

CounterReader &CounterReader::shared() {
	static CounterReader reader;
	return reader;
}

void CounterReader::hold(CounterMask mask) {
	const CounterMask before = holds_.held();
	holds_.hold(mask);
	const CounterMask begun = holds_.held() & ~before;
	// A counter whose hold begins shows nothing of an earlier hold.
	worker_.in_force().forget(begun);
	if ((begun & ADAPTER_COUNTERS) != 0) {
		const godot::CharWideString name =
				godot::RenderingServer::get_singleton()->get_video_adapter_name().wide_string();
		engine_adapter_.assign(name.get_data() != nullptr ? name.get_data() : L"");
	}
}

void CounterReader::release(CounterMask mask) {
	holds_.release(mask);
	worker_.in_force().forget(ALL_COUNTERS & ~holds_.held());
}

void CounterReader::claim() {
	if (worker_.claim()) {
		// A counter let go while it was read shows nothing, and one whose hold began again since the ask waits for
		// the read that starts its span afresh.
		worker_.in_force().forget((ALL_COUNTERS & ~holds_.held()) | holds_.begun());
	}
}

void CounterReader::refresh(std::int64_t now_usec) {
	claim();
	if (holds_.held() == 0 || !worker_.due(now_usec)) {
		return;
	}
	// No read is in flight, so the worker reads nothing of the request while it is written.
	request_.mask = holds_.held();
	request_.begun = holds_.take_begun();
	if (request_adapter_ != engine_adapter_) {
		request_adapter_ = engine_adapter_;
	}
	request_.adapter_name = request_adapter_;
	worker_.ask();
}

void CounterReader::shut_down() {
	worker_.stop();
	platform_.close();
	holds_ = HoldMask{};
	discard_ = RateDiscard{};
	request_ = CounterRequest{};
}

void CounterReader::read(CounterReading &reading) {
	discard_.restart(request_.begun);
	reading.forget(ALL_COUNTERS & ~request_.mask);
	platform_.read(request_, reading);
	discard_.apply(request_.mask, reading);
	reading.taken_at_usec = ticks_usec();
}

} // namespace gubbins::counters
