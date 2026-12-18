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

/// `text` into `wide`, its room kept.
void assign_wide(std::wstring &wide, const godot::String &text) {
	const godot::CharWideString chars = text.wide_string();
	wide.assign(chars.get_data() != nullptr ? chars.get_data() : L"");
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
		godot::RenderingServer *server = godot::RenderingServer::get_singleton();
		assign_wide(engine_adapter_.name, server->get_video_adapter_name());
		assign_wide(engine_adapter_.vendor, server->get_video_adapter_vendor());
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
	if (request_adapter_.name != engine_adapter_.name) {
		request_adapter_.name = engine_adapter_.name;
	}
	if (request_adapter_.vendor != engine_adapter_.vendor) {
		request_adapter_.vendor = engine_adapter_.vendor;
	}
	request_.adapter_name = request_adapter_.name;
	request_.adapter_vendor = request_adapter_.vendor;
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
