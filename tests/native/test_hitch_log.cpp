// Pins HitchLog, the hitch recorder's logic, on fed frames. The regressions each catches: a pre-roll longer than its
// setting, or one that loses the frames before the half it fills now; a pre-roll whose spans pass half a hitch's room
// (no room left for the hitch itself); a hitch frame missing from its own record, or its peak, run or medians wrong; a
// run of hitch frames split into several hitches; a post-roll longer or shorter than its setting, or one that a new
// hitch does not end; a hitch opened again by the frames after it; a run's first frame misnumbered, so a post-roll cut
// by the next hitch is not where that hitch begins; the oldest hitch not the one replaced, or a hitch handed out
// overwritten by a later one; a slot whose record is held making a record in the frame although a spare was prepared,
// or spares kept past the records held; spares made for every held slot rather than only the slots a hitch can open
// in before the next preparation, or none for the second of those (a hitch opening as the one before it is recorded);
// a restart that loses the open hitch; the top scopes out of order; the
// counters that changed not listed, or listed out of the order asked; the largest part misjudged; and a frame that is not
// judged opening a hitch, moving the median, or missing from the pre-roll and the open hitch.
#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

#include "modules/capture/logic/hitch_log.h"

using gubbins::capture::CaptureEnd;
using gubbins::capture::CaptureRecord;
using gubbins::capture::counter_changes;
using gubbins::capture::HitchDetector;
using gubbins::capture::HitchLog;
using gubbins::capture::HitchPart;
using gubbins::capture::HitchSettings;
using gubbins::capture::ScopeId;
using gubbins::capture::ScopeSpan;
using gubbins::capture::ScopeTotals;
using gubbins::logic::FrameMarks;
using gubbins::logic::FrameParts;

namespace {

constexpr double NORMAL_MS = 10.0;
constexpr double SPIKE_MS = 150.0;

HitchSettings small_settings() {
	HitchSettings settings;
	settings.pre_roll = 4;
	settings.post_roll = 3;
	settings.max_spans = 64;
	settings.keep = 2;
	settings.counters = 2;
	return settings;
}

/// Feeds frames to a log as the recording does: each frame's spans, then the frame, a millisecond of time a
/// millisecond of frame, numbered from 1.
class Feeder {
public:
	explicit Feeder(HitchLog &log) : log_(&log) {}

	/// One frame of `frame_ms` with `spans` spans of the scope `scope`, each `span_ms` long; answers what it did.
	HitchLog::Closed frame(double frame_ms, std::size_t spans = 0, ScopeId scope = 1, double span_ms = 0.1) {
		totals_.clear();
		for (std::size_t index = 0; index < spans; ++index) {
			ScopeSpan span;
			span.start_usec = now_usec_ + static_cast<std::int64_t>(index);
			span.end_usec = span.start_usec + static_cast<std::int64_t>(span_ms * 1000.0);
			span.id = scope;
			log_->add_span(span, 0);
			totals_.add(span);
		}
		FrameParts parts;
		parts.frame_ms = frame_ms;
		parts.process_ms = frame_ms * 0.5;
		parts.work_ms = parts.process_ms;
		FrameMarks marks;
		marks.start_usec = now_usec_;
		now_usec_ += static_cast<std::int64_t>(frame_ms * 1000.0);
		marks.end_usec = now_usec_;
		return log_->add_frame(parts, marks, counters, totals_, ++number_, judged);
	}

	/// `count` normal frames, answering whether any opened or recorded a hitch.
	bool normal(std::size_t count, std::size_t spans = 0) {
		bool any = false;
		for (std::size_t index = 0; index < count; ++index) {
			const HitchLog::Closed closed = frame(NORMAL_MS, spans);
			any = any || closed.opened || closed.recorded;
		}
		return any;
	}

	/// Warms the log's median up with normal frames.
	void warm_up(std::size_t spans = 0) { normal(HitchDetector::WINDOW_FRAMES, spans); }

	std::int64_t number() const { return number_; }
	std::int64_t now_usec() const { return now_usec_; }

	std::array<double, 2> counters{ 0.0, 0.0 };
	/// Whether the frames fed are judged (off: as a headset that is not in use draws them).
	bool judged = true;

private:
	HitchLog *log_;
	ScopeTotals totals_;
	std::int64_t now_usec_ = 1'000'000;
	std::int64_t number_ = 0;
};

} // namespace

TEST_CASE("a spike is caught with its pre-roll, itself and its post-roll") {
	HitchLog log(small_settings());
	Feeder feed(log);
	feed.warm_up();
	CHECK(log.warmed_up());
	CHECK(log.count() == 0);
	const HitchLog::Closed spike = feed.frame(SPIKE_MS, 2, 7, 140.0);
	CHECK(spike.opened);
	CHECK_FALSE(spike.recorded);
	const std::int64_t spike_number = feed.number();
	CHECK_FALSE(feed.frame(NORMAL_MS).recorded);
	CHECK_FALSE(feed.frame(NORMAL_MS).recorded);
	const HitchLog::Closed last = feed.frame(NORMAL_MS);
	CHECK(last.recorded);
	CHECK_FALSE(last.opened);
	CHECK_FALSE(log.is_open());

	REQUIRE(log.count() == 1);
	const auto &hitch = log.at(0);
	const CaptureRecord &record = *hitch.record;
	CHECK(record.frames().size() == 4 + 1 + 3);
	CHECK(record.ended() == CaptureEnd::ASKED);
	CHECK(hitch.summary.first == 4);
	CHECK(hitch.summary.peak == 4);
	CHECK(hitch.summary.run_frames == 1);
	CHECK(hitch.summary.post_roll_frames == 3);
	CHECK(hitch.summary.frame_number == spike_number);
	CHECK(hitch.summary.serial == 1);
	CHECK(record.frames()[4].parts.frame_ms == SPIKE_MS);
	CHECK(record.frames()[3].parts.frame_ms == NORMAL_MS);
	CHECK(record.spans_of(record.frames()[4]).size() == 2);
	CHECK(hitch.summary.median_frame_ms == doctest::Approx(NORMAL_MS));
	CHECK(hitch.summary.median_work_ms == doctest::Approx(NORMAL_MS * 0.5));
	REQUIRE(hitch.summary.top_scope_count == 1);
	CHECK(hitch.summary.top_scopes[0].id == 7);
	CHECK(hitch.summary.top_scopes[0].calls == 2);
	CHECK(hitch.summary.top_scopes[0].ms == doctest::Approx(280.0));
	// Its frames lie in order, so an export's times run forward.
	for (std::size_t index = 1; index < record.frames().size(); ++index) {
		CHECK(record.frames()[index].marks.start_usec > record.frames()[index - 1].marks.start_usec);
	}
	CHECK(log.recorded() == 1);
}

TEST_CASE("a frame that is not judged is kept, opens no hitch and leaves the median alone") {
	HitchLog log(small_settings());
	Feeder feed(log);
	feed.warm_up();
	feed.judged = false;
	// Long enough to fill the median's window, were they counted.
	for (std::size_t frame = 0; frame < HitchDetector::WINDOW_FRAMES; ++frame) {
		CHECK_FALSE(feed.frame(SPIKE_MS).opened);
	}
	CHECK(log.count() == 0);
	feed.judged = true;
	CHECK(feed.frame(SPIKE_MS).opened);
	// An open hitch keeps them as its post-roll, and none lengthens its run.
	feed.judged = false;
	CHECK_FALSE(feed.frame(SPIKE_MS).recorded);
	CHECK_FALSE(feed.frame(SPIKE_MS).recorded);
	CHECK(feed.frame(SPIKE_MS).recorded);
	REQUIRE(log.count() == 1);
	const auto &hitch = log.at(0);
	CHECK(hitch.summary.median_frame_ms == doctest::Approx(NORMAL_MS));
	CHECK(hitch.summary.run_frames == 1);
	CHECK(hitch.summary.post_roll_frames == 3);
	CHECK(hitch.record->frames().size() == 4 + 1 + 3);
	CHECK(hitch.record->frames()[3].parts.frame_ms == SPIKE_MS);
}

TEST_CASE("the frames after a hitch open nothing until the next spike") {
	HitchLog log(small_settings());
	Feeder feed(log);
	feed.warm_up();
	feed.frame(SPIKE_MS);
	CHECK(feed.normal(3)); // the post-roll records it
	CHECK_FALSE(feed.normal(50)); // recovered: nothing opens
	CHECK(log.count() == 1);
	CHECK(feed.frame(SPIKE_MS).opened);
	feed.normal(3);
	CHECK(log.count() == 2);
	CHECK(log.at(1).summary.serial == 2);
}

TEST_CASE("an open hitch tells its peak at once, and not only after its post-roll") {
	HitchLog log(small_settings());
	Feeder feed(log);
	feed.normal(HitchDetector::WINDOW_FRAMES);
	CHECK(log.unfinished() == nullptr);
	feed.frame(SPIKE_MS);
	REQUIRE(log.unfinished() != nullptr);
	const std::int64_t first = log.unfinished()->summary.frame_number;
	CHECK(first == static_cast<std::int64_t>(HitchDetector::WINDOW_FRAMES) + 1);
	// A longer frame of the same run takes the peak.
	feed.frame(SPIKE_MS * 2.0);
	REQUIRE(log.unfinished() != nullptr);
	CHECK(log.unfinished()->summary.frame_number == first + 1);
	feed.normal(small_settings().post_roll);
	CHECK(log.unfinished() == nullptr);
	CHECK(log.at(log.count() - 1).summary.frame_number == first + 1);
}

TEST_CASE("consecutive hitch frames are one hitch, its peak the longest") {
	HitchLog log(small_settings());
	Feeder feed(log);
	feed.warm_up();
	CHECK(feed.frame(SPIKE_MS).opened);
	const HitchLog::Closed second = feed.frame(SPIKE_MS * 2.0, 1, 3);
	CHECK_FALSE(second.opened);
	const std::int64_t peak_number = feed.number();
	CHECK_FALSE(feed.frame(SPIKE_MS).opened);
	feed.normal(3);
	REQUIRE(log.count() == 1);
	const auto &summary = log.at(0).summary;
	CHECK(summary.run_frames == 3);
	CHECK(summary.first == 4);
	CHECK(summary.peak == 5);
	CHECK(summary.frame_number == peak_number);
	CHECK(summary.first_frame_number == peak_number - 1);
	CHECK(summary.top_scopes[0].id == 3);
	CHECK(summary.post_roll_frames == 3);
	CHECK(log.at(0).record->frames().size() == 4 + 3 + 3);
}

TEST_CASE("a spike in a post-roll ends it and opens the next hitch") {
	HitchLog log(small_settings());
	Feeder feed(log);
	feed.warm_up();
	feed.frame(SPIKE_MS);
	feed.frame(NORMAL_MS);
	const HitchLog::Closed next = feed.frame(SPIKE_MS);
	const std::int64_t next_number = feed.number();
	CHECK(next.recorded);
	CHECK(next.opened);
	CHECK(log.is_open());
	REQUIRE(log.count() == 1);
	// The first is recorded with the post-roll it had, the next hitch's frame its last.
	CHECK(log.at(0).summary.post_roll_frames == 2);
	CHECK(log.at(0).record->frames().size() == 4 + 1 + 2);
	feed.normal(3);
	REQUIRE(log.count() == 2);
	// The cut post-roll's last frame is the next hitch's first, by number.
	const auto &first = log.at(0).summary;
	CHECK(first.first_frame_number + first.run_frames + first.post_roll_frames - 1 == next_number);
	CHECK(log.at(1).summary.first_frame_number == next_number);
	// The next hitch's pre-roll holds the frames before it, the first hitch's among them.
	CHECK(log.at(1).summary.first == 4);
	CHECK(log.at(1).record->frames()[2].parts.frame_ms == SPIKE_MS);
}

TEST_CASE("the pre-roll holds its setting's frames whichever half is filling") {
	for (std::size_t before = 0; before < 12; ++before) {
		CAPTURE(before);
		HitchLog log(small_settings());
		Feeder feed(log);
		feed.warm_up();
		feed.normal(before);
		feed.frame(SPIKE_MS);
		feed.normal(3);
		REQUIRE(log.count() == 1);
		CHECK(log.at(0).summary.first == 4);
		// The four frames just before the spike, in order, with no gap.
		const auto frames = log.at(0).record->frames();
		for (std::size_t index = 1; index <= 4; ++index) {
			CHECK(frames[index].marks.start_usec == frames[index - 1].marks.end_usec);
		}
	}
}

TEST_CASE("the pre-roll keeps no more spans than half a hitch's room") {
	HitchSettings settings = small_settings();
	settings.max_spans = 16; // half: 8 spans, so two frames of 3 and no more
	HitchLog log(settings);
	Feeder feed(log);
	feed.warm_up(3);
	feed.frame(SPIKE_MS, 3);
	feed.normal(3, 3);
	REQUIRE(log.count() == 1);
	const auto &hitch = log.at(0);
	CHECK(hitch.summary.first == 1);
	std::size_t spans = 0;
	for (std::size_t index = 0; index <= hitch.summary.first; ++index) {
		spans += hitch.record->frames()[index].span_count;
	}
	CHECK(spans <= 8);
	CHECK(hitch.record->spans_of(hitch.record->frames()[hitch.summary.first]).size() == 3);
	CHECK(hitch.summary.dropped_spans == 0);
}

TEST_CASE("a frame's spans past the pre-roll's room are dropped and counted, the frame kept") {
	HitchSettings settings = small_settings();
	settings.max_spans = 8; // half: 4
	HitchLog log(settings);
	Feeder feed(log);
	feed.warm_up();
	feed.frame(SPIKE_MS, 6);
	feed.normal(3);
	REQUIRE(log.count() == 1);
	const auto &hitch = log.at(0);
	CHECK(hitch.summary.dropped_spans == 2);
	CHECK(hitch.record->spans_of(hitch.record->frames()[hitch.summary.first]).size() == 4);
	REQUIRE(hitch.summary.top_scope_count == 1);
	CHECK(hitch.summary.top_scopes[0].calls == 6); // the totals count every span
}

TEST_CASE("the oldest hitch is replaced, and one handed out is never overwritten") {
	HitchLog log(small_settings());
	Feeder feed(log);
	feed.warm_up();
	for (int hitch = 0; hitch < 2; ++hitch) {
		feed.frame(SPIKE_MS);
		feed.normal(10);
	}
	REQUIRE(log.count() == 2);
	const std::shared_ptr<CaptureRecord> handed_out = log.at(0).record;
	const std::int64_t first_start = handed_out->frames()[0].marks.start_usec;
	const std::size_t first_frames = handed_out->frames().size();
	feed.frame(SPIKE_MS);
	CHECK(log.count() == 1); // the oldest is replaced as the new one opens
	feed.normal(3);
	REQUIRE(log.count() == 2);
	CHECK(log.at(0).summary.serial == 2);
	CHECK(log.at(1).summary.serial == 3);
	CHECK(log.at(1).record != handed_out);
	CHECK(handed_out->frames().size() == first_frames);
	CHECK(handed_out->frames()[0].marks.start_usec == first_start);
	CHECK(log.recorded() == 3);
}

TEST_CASE("a slot whose record is held takes a spare prepared off the frame") {
	HitchLog log(small_settings());
	Feeder feed(log);
	feed.warm_up();
	for (int hitch = 0; hitch < 2; ++hitch) {
		feed.frame(SPIKE_MS);
		feed.normal(10);
	}
	REQUIRE(log.count() == 2);
	log.prepare_spares();
	CHECK(log.spares() == 0); // nothing handed out holds a record
	std::shared_ptr<CaptureRecord> held = log.at(0).record;
	log.prepare_spares();
	REQUIRE(log.spares() == 1);
	feed.frame(SPIKE_MS); // opens in the held hitch's slot
	CHECK(log.spares() == 0); // the slot took the spare
	feed.normal(3);
	REQUIRE(log.count() == 2);
	CHECK(log.at(1).record != held);
	CHECK(log.at(1).record->frames().size() == 4 + 1 + 3);
	// The holder lets go: the spare made for it is let go too.
	held = log.at(1).record;
	log.prepare_spares();
	CHECK(log.spares() == 1);
	held.reset();
	log.prepare_spares();
	CHECK(log.spares() == 0);
}

TEST_CASE("spares are made only for the held slots a hitch can open in before the next preparation") {
	HitchSettings settings = small_settings();
	settings.keep = 6;
	HitchLog log(settings);
	Feeder feed(log);
	feed.warm_up();
	for (std::size_t hitch = 0; hitch < settings.keep; ++hitch) {
		feed.frame(SPIKE_MS);
		feed.normal(10);
	}
	REQUIRE(log.count() == settings.keep);
	// Every hitch handed out and held, as a get-all leaves them while it prepares: only the next slots to open need one.
	std::vector<std::shared_ptr<CaptureRecord>> held;
	for (std::size_t index = 0; index < log.count(); ++index) {
		held.push_back(log.at(index).record);
	}
	log.prepare_spares();
	CHECK(log.spares() == HitchLog::OPENS_BETWEEN_PREPARATIONS);
	// A hitch opens in the oldest held slot, and a hitch frame in its post-roll records it and opens the next in the
	// following held slot, on the same frame, before any preparation: each takes a spare, neither makes a record.
	CHECK(feed.frame(SPIKE_MS).opened);
	CHECK(log.spares() == 1);
	feed.normal(1);
	const HitchLog::Closed closed = feed.frame(SPIKE_MS);
	CHECK(closed.recorded);
	CHECK(closed.opened);
	CHECK(log.spares() == 0);
	feed.normal(3);
	REQUIRE(log.count() == settings.keep);
	for (std::size_t index = 0; index < held.size(); ++index) {
		CHECK(log.at(settings.keep - 2).record != held[index]);
		CHECK(log.at(settings.keep - 1).record != held[index]);
	}
	CHECK(held[0]->frames().size() == 4 + 1 + 3); // the replaced hitches' frames are left to their holder
	CHECK(held[1]->frames().size() == 4 + 1 + 3);
	// The next slots to open are held again: two spares, however many more are held.
	log.prepare_spares();
	CHECK(log.spares() == HitchLog::OPENS_BETWEEN_PREPARATIONS);
	held.clear();
	log.prepare_spares();
	CHECK(log.spares() == 0);
}

TEST_CASE("a restart records the open hitch as it is and warms up afresh") {
	HitchLog log(small_settings());
	Feeder feed(log);
	feed.warm_up();
	feed.frame(SPIKE_MS);
	feed.frame(NORMAL_MS);
	CHECK(log.restart());
	REQUIRE(log.count() == 1);
	CHECK(log.at(0).summary.post_roll_frames == 1);
	CHECK_FALSE(log.warmed_up());
	CHECK_FALSE(log.restart());
	CHECK_FALSE(feed.frame(SPIKE_MS).opened);
	log.clear();
	CHECK(log.count() == 0);
}

TEST_CASE("the hitches recorded since a time are counted") {
	HitchLog log(small_settings());
	Feeder feed(log);
	feed.warm_up();
	feed.frame(SPIKE_MS);
	feed.normal(3);
	const std::int64_t between = feed.now_usec();
	feed.frame(SPIKE_MS);
	feed.normal(3);
	CHECK(log.recorded_since(0) == 2);
	CHECK(log.recorded_since(between) == 1);
	CHECK(log.recorded_since(feed.now_usec()) == 0);
}

TEST_CASE("the top scopes are the costliest of the peak frame, in order") {
	HitchSettings settings = small_settings();
	settings.max_spans = 1'024;
	HitchLog log(settings);
	Feeder feed(log);
	feed.warm_up();
	// Seven scopes of rising cost in the one frame, the totals built as the recording builds them.
	ScopeTotals totals;
	for (ScopeId id = 1; id <= 7; ++id) {
		ScopeSpan span;
		span.id = id;
		span.end_usec = static_cast<std::int64_t>(id) * 1000;
		log.add_span(span, 0);
		totals.add(span);
	}
	FrameParts parts;
	parts.frame_ms = SPIKE_MS;
	FrameMarks marks;
	marks.start_usec = feed.now_usec();
	marks.end_usec = marks.start_usec + 150'000;
	const std::array<double, 2> counters{ 0.0, 0.0 };
	CHECK(log.add_frame(parts, marks, counters, totals, 999).opened);
	log.restart();
	const auto &summary = log.at(0).summary;
	REQUIRE(summary.top_scope_count == 5);
	for (std::size_t index = 0; index < 5; ++index) {
		CHECK(static_cast<std::size_t>(summary.top_scopes[index].id) == 7 - index);
	}
}

TEST_CASE("the counters that changed over a hitch are listed, in the order asked") {
	HitchLog log(small_settings());
	Feeder feed(log);
	feed.warm_up();
	feed.counters = { 5.0, 40.0 };
	feed.normal(2);
	feed.counters = { 6.0, 41.0 };
	feed.frame(SPIKE_MS);
	feed.normal(3);
	REQUIRE(log.count() == 1);
	const std::array<std::size_t, 1> compiles_first{ 1 };
	const auto changes = counter_changes(log.at(0), compiles_first);
	REQUIRE(changes.size() == 2);
	CHECK(changes[0].counter == 1);
	CHECK(changes[0].before == 40.0);
	CHECK(changes[0].after == 41.0);
	CHECK(changes[1].counter == 0);
	CHECK(counter_changes(log.at(0), {}).front().counter == 0);
}

TEST_CASE("the largest part of a frame is judged, the wait among them") {
	FrameParts parts;
	parts.frame_ms = 30.0;
	parts.physics_ms = 2.0;
	parts.process_ms = 20.0;
	parts.draw_ms = 3.0;
	parts.work_ms = 25.0;
	CHECK(gubbins::capture::largest_part(parts) == HitchPart::PROCESS);
	parts.frame_ms = 60.0;
	CHECK(gubbins::capture::largest_part(parts) == HitchPart::WAIT);
	parts.frame_ms = 25.0;
	parts.draw_ms = 21.0;
	CHECK(gubbins::capture::largest_part(parts) == HitchPart::DRAW);
	CHECK(std::string_view(gubbins::capture::hitch_part_name(HitchPart::PHYSICS)) == "physics");
}
