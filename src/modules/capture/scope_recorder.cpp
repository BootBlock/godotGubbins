#include "modules/capture/scope_recorder.h"

#include <algorithm>
#include <limits>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/array.hpp>

#include "core/gubbins_probes.h"
#include "core/text.h"
#include "modules/capture/name_key.h"
#include "modules/capture/scope_calls.h"

namespace gubbins::capture {

namespace {

/// The recorder while the module runs: read on any thread, so a thread ending after it is gone touches nothing.
std::atomic<ScopeRecorder *> running_recorder{ nullptr };

int64_t now_usec() {
	return static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec());
}

/// The step of the frame the main thread is in.
FrameStep step_now() {
	const godot::Engine *engine = godot::Engine::get_singleton();
	return FrameStep{ engine->get_physics_frames(), engine->is_in_physics_frame() };
}

/// The calling thread's place in the recording and its stack and ring, given back as the thread ends.
struct ThreadPlace {
	ThreadScopes *scopes = nullptr;
	ThreadPlaces::Standing standing;

	ThreadPlace() = default;
	ThreadPlace(const ThreadPlace &) = delete;
	ThreadPlace &operator=(const ThreadPlace &) = delete;
	~ThreadPlace() {
		if (scopes != nullptr) {
			if (ScopeRecorder *recorder = running_recorder.load(std::memory_order_acquire)) {
				recorder->release_thread(*scopes, standing);
			}
		}
	}
};

thread_local ThreadPlace this_thread;

} // namespace

void begin_recorded(const godot::StringName &name, const godot::Object *subject) {
	if (ScopeRecorder *recorder = running_recorder.load(std::memory_order_acquire)) {
		recorder->begin(name, subject != nullptr ? subject->get_instance_id() : 0);
	}
}

void elements_recorded(std::int64_t count) {
	if (ScopeRecorder *recorder = running_recorder.load(std::memory_order_acquire)) {
		recorder->elements(count);
	}
}

void end_recorded() {
	if (ScopeRecorder *recorder = running_recorder.load(std::memory_order_acquire)) {
		recorder->end();
	}
}

void end_with_recorded(const godot::Variant &result) {
	if (ScopeRecorder *recorder = running_recorder.load(std::memory_order_acquire)) {
		const std::int64_t ended = now_usec(); // Before the hash, which is no part of the scope.
		recorder->end_with(ended, result.hash());
	}
}

void end_with_hash_recorded(std::int64_t result_hash) {
	if (ScopeRecorder *recorder = running_recorder.load(std::memory_order_acquire)) {
		// Every bit counts, so a hash of 64 bits loses none of its difference where its low half is the same.
		const auto bits = static_cast<std::uint64_t>(result_hash);
		recorder->end_with(now_usec(), static_cast<std::uint32_t>((bits ^ (bits >> 32U)) & 0xFFFFFFFFU));
	}
}

ScopeRecorder *ScopeRecorder::get() {
	return running_recorder.load(std::memory_order_acquire);
}

void ScopeRecorder::start_module() {
	if (running_recorder.load(std::memory_order_acquire) == nullptr) {
		running_recorder.store(new ScopeRecorder(), std::memory_order_release);
	}
}

void ScopeRecorder::shut_down() {
	recording.store(false, std::memory_order_release);
	delete running_recorder.exchange(nullptr, std::memory_order_acq_rel);
}

ScopeRecorder::ScopeRecorder() : windows_(static_cast<std::size_t>(GubbinsSampler::WINDOW_FRAMES)) {
	left_open_.reserve(8);
}

ScopeRecorder::~ScopeRecorder() {
	recording.store(false, std::memory_order_release);
	if (sampler_.is_valid()) {
		sampler_->remove_frame_listener(this);
		sampler_.unref();
		GubbinsProbes::get_shared()->release_sampler();
	}
}

void ScopeRecorder::acquire() {
	if (holders_.acquire() == logic::ProbeChange::TURNED_ON) {
		sampler_ = GubbinsProbes::get_shared()->acquire_sampler();
		sampler_->add_frame_listener(this);
		starting_ = true;
	}
}

void ScopeRecorder::release() {
	const logic::ProbeChange change = holders_.release();
	ERR_FAIL_COND_MSG(change == logic::ProbeChange::UNBALANCED,
			"godotGubbins: the cost scopes' recording was released more often than it was held.");
	if (change != logic::ProbeChange::TURNED_OFF) {
		return;
	}
	recording.store(false, std::memory_order_release);
	starting_ = false;
	sampler_->remove_frame_listener(this);
	sampler_.unref();
	GubbinsProbes::get_shared()->release_sampler();
	windows_.clear();
	totals_.clear();
	own_times_.clear();
	if (notes_ != nullptr) {
		notes_->changes.clear();
		notes_->sight.next_frame();
	}
}

void ScopeRecorder::add_sink(ScopeSink *sink) {
	ERR_FAIL_NULL(sink);
	sinks_.add(sink);
}

void ScopeRecorder::remove_sink(ScopeSink *sink) {
	sinks_.remove(sink);
}

ScopeId ScopeRecorder::id_of(const godot::StringName &name) {
	const void *key = key_of(name);
	if (key == nullptr) {
		if (!reported_empty_.exchange(true, std::memory_order_relaxed)) {
			ERR_PRINT("GubbinsScope: a scope was begun with no name; it is counted under \"" +
					godot::String(OVERFLOW_NAME) + "\".");
		}
		return OVERFLOW_SCOPE;
	}
	if (const std::optional<ScopeId> found = table_.lookup(key)) {
		return *found;
	}
	return intern(name, key);
}

ScopeId ScopeRecorder::intern(const godot::StringName &name, const void *key) {
	const ScopeNames::Interned interned = table_.intern(key, [&](const ScopeNames::Interned &added) {
		if (added.key_index != ScopeNames::NO_KEY) {
			keys_[added.key_index] = name;
		}
		if (added.added) {
			names_[added.id] = name;
		}
	});
	if (interned.first_overflow) {
		ERR_PRINT(godot::vformat("GubbinsScope: more than %d scope names; \"%s\" and every later new name are counted "
								 "under \"%s\".",
				static_cast<int64_t>(ScopeNames::MAX_NAMES), name, godot::String(OVERFLOW_NAME)));
	}
	return interned.id;
}

std::optional<ScopeId> ScopeRecorder::find_id(const godot::StringName &name) const {
	const void *key = key_of(name);
	return key != nullptr ? table_.find(key) : std::nullopt;
}

bool ScopeRecorder::can_name(const godot::StringName &name) const {
	const std::optional<ScopeId> id = find_id(name);
	return id.has_value() ? *id != OVERFLOW_SCOPE : table_.count() < ScopeNames::MAX_NAMES;
}

void ScopeRecorder::watch(const godot::StringName &name, bool with_notes) {
	if (with_notes && note_readers_.acquire() == logic::ProbeChange::TURNED_ON) {
		notes_ = std::make_unique<Notes>();
	}
	const std::optional<ScopeId> id = find_id(name);
	if (id.has_value() && *id != OVERFLOW_SCOPE) {
		windows_.watch(*id, with_notes);
	} else {
		pending_.add(key_of(name), with_notes);
	}
}

void ScopeRecorder::unwatch(const godot::StringName &name, bool with_notes) {
	if (!pending_.take(key_of(name), with_notes)) {
		const std::optional<ScopeId> id = find_id(name);
		if (id.has_value() && windows_.unwatch(*id, with_notes) && notes_ != nullptr) {
			notes_->changes.forget(*id);
		}
	}
	if (with_notes && note_readers_.release() == logic::ProbeChange::TURNED_OFF) {
		notes_.reset();
	}
}

godot::StringName ScopeRecorder::name_of(ScopeId id) const {
	return id < ScopeNames::MAX_NAMES ? names_[id] : godot::StringName(OVERFLOW_NAME);
}

godot::PackedStringArray ScopeRecorder::names() const {
	godot::PackedStringArray all;
	const std::size_t count = table_.count();
	for (std::size_t id = 0; id < count; ++id) {
		all.push_back(godot::String(names_[id]));
	}
	return all;
}

std::vector<std::string> ScopeRecorder::names_utf8() const {
	std::vector<std::string> all(SCOPE_IDS);
	const std::size_t count = table_.count();
	for (std::size_t id = 0; id < count; ++id) {
		all[id] = utf8_of(godot::String(names_[id]));
	}
	all[OVERFLOW_SCOPE] = OVERFLOW_NAME;
	return all;
}

std::vector<std::string> ScopeRecorder::thread_names() const {
	std::vector<std::string> all(MAX_THREADS);
	all[0] = "Main thread";
	for (std::size_t place = 1; place < MAX_THREADS; ++place) {
		all[place] = "Thread " + std::to_string(place);
	}
	return all;
}

ThreadScopes *ScopeRecorder::thread_scopes() {
	if (this_thread.scopes != nullptr || !places_.may_ask(this_thread.standing)) {
		return this_thread.scopes;
	}
	godot::OS *os = godot::OS::get_singleton();
	const bool main = os->get_thread_caller_id() == os->get_main_thread_id();
	if (!places_.take(main, this_thread.standing)) {
		return nullptr;
	}
	// The place is this thread's alone until it is given back, so its stack and ring are made, once, with no lock.
	const std::size_t place = this_thread.standing.place;
	if (made_[place] == nullptr) {
		made_[place] = std::make_unique<ThreadScopes>(
				place == 0 ? ThreadScopes::OpenBefore::NOTHING : ThreadScopes::OpenBefore::UNKNOWN);
		threads_[place].store(made_[place].get(), std::memory_order_release);
	}
	this_thread.scopes = made_[place].get();
	return this_thread.scopes;
}

void ScopeRecorder::release_thread(ThreadScopes &scopes, ThreadPlaces::Standing &standing) {
	// On the ending thread, its producer: what it left open is forgotten before another thread takes its place.
	scopes.restart(0);
	places_.give_back(standing);
}

void ScopeRecorder::begin(const godot::StringName &name, std::uint64_t subject) {
	ThreadScopes *scopes = thread_scopes();
	if (scopes == nullptr) {
		return;
	}
	const std::uint32_t generation = generation_.load(std::memory_order_acquire);
	if (scopes->generation() != generation) {
		scopes->restart(generation);
	}
	const ScopeId id = id_of(name);
	scopes->begin(id, now_usec(), subject);
}

void ScopeRecorder::elements(std::int64_t count) {
	ThreadScopes *scopes = this_thread.scopes;
	if (scopes == nullptr || scopes->generation() != generation_.load(std::memory_order_acquire)) {
		return; // No scope of this recording is open on the thread.
	}
	scopes->set_elements(static_cast<std::uint32_t>(
			std::clamp<std::int64_t>(count, 0, std::numeric_limits<std::uint32_t>::max())));
}

ThreadScopes *ScopeRecorder::ending_scopes() {
	// A thread with no place (never the main thread while recording) began no scope of the recording: its end closes
	// one begun before, and is passed over.
	ThreadScopes *scopes = this_thread.scopes;
	if (scopes == nullptr) {
		return nullptr;
	}
	const std::uint32_t generation = generation_.load(std::memory_order_acquire);
	if (scopes->generation() != generation) {
		scopes->restart(generation);
	}
	return scopes;
}

void ScopeRecorder::end() {
	if (ThreadScopes *scopes = ending_scopes()) {
		scopes->end(now_usec());
	}
}

void ScopeRecorder::end_with(std::int64_t usec, std::uint32_t result_hash) {
	if (ThreadScopes *scopes = ending_scopes()) {
		// Only the main thread runs in the frame's steps: a worker's calls are told apart by their order in the frame.
		const bool main = this_thread.standing.place == 0;
		scopes->end_with(usec, result_hash, main ? step_now() : FrameStep{});
	}
}

void ScopeRecorder::frame_timed(const logic::FrameParts &frame, const logic::FrameMarks &marks) {
	if (starting_) {
		// The recording starts as a frame ends, so its first frame is whole and no scope is open across its start on
		// the main thread. A span of an earlier recording still in a ring is passed over by its generation. The main
		// thread takes its place now, so an end there with nothing open is counted even before its first begin.
		starting_ = false;
		const std::uint32_t generation = generation_.load(std::memory_order_relaxed) + 1;
		generation_.store(generation, std::memory_order_release);
		if (ThreadScopes *main = thread_scopes()) {
			main->restart(generation);
		}
		recording.store(true, std::memory_order_release);
		return;
	}
	if (!recording.load(std::memory_order_relaxed)) {
		return;
	}
	drain();
	report_faults();
	report_left_open();
	windows_.push(totals_);
	sinks_.tell([&](ScopeSink &sink) { sink.scope_frame(frame, marks, totals_); });
	totals_.clear();
	if (notes_ != nullptr) {
		notes_->changes.next_frame([](std::uint64_t subject) { return ScopeSight::is_freed(subject); });
		notes_->sight.next_frame();
	}
}

SpanNotes ScopeRecorder::notes_of(const ScopeSpan &span) {
	SpanNotes notes;
	if (span.subject != 0) {
		notes.sight = notes_->sight.of(span.subject);
	}
	if (span.has_result()) {
		notes.change = notes_->changes.note(span.id, span.subject, span.result_hash, span.in_physics());
	}
	return notes;
}

void ScopeRecorder::drain() {
	const std::uint32_t generation = generation_.load(std::memory_order_relaxed);
	// Every scope the main thread ended this frame has its name interned by now.
	pending_.settle(table_, windows_);
	for (std::size_t place = 0; place < MAX_THREADS; ++place) {
		ThreadScopes *scopes = threads_[place].load(std::memory_order_acquire);
		if (scopes == nullptr) {
			continue;
		}
		const auto thread = static_cast<std::uint8_t>(place);
		scopes->drain([&](const ScopeSpan &span) {
			if (span.generation != generation) {
				return;
			}
			if (notes_ != nullptr && span.starts_step()) {
				notes_->changes.next_step();
			}
			if (windows_.notes_watched(span.id)) {
				totals_.add(span, notes_of(span));
			} else {
				totals_.add(span);
			}
			if (place == 0) {
				const std::int64_t own_usec = own_times_.of(span);
				totals_.add_own(span.id, own_usec);
				windows_.add_call(span, own_usec);
			}
			sinks_.tell([&](ScopeSink &sink) { sink.scope_span(span, thread); });
		});
		if (place == 0 && scopes->depth() == 0) {
			own_times_.clear();
		}
	}
}

void ScopeRecorder::report_faults() {
	std::uint64_t unmatched = 0;
	std::uint64_t too_deep = 0;
	for (const std::atomic<ThreadScopes *> &place : threads_) {
		if (const ThreadScopes *scopes = place.load(std::memory_order_acquire)) {
			unmatched += scopes->unmatched_ends();
			too_deep += scopes->too_deep();
		}
	}
	if (unmatched > 0 && !reported_unmatched_) {
		reported_unmatched_ = true;
		ERR_PRINT("GubbinsScope.end: no scope was open on its thread; each end closes the scope its thread began last.");
	}
	if (too_deep > 0 && !reported_too_deep_) {
		reported_too_deep_ = true;
		ERR_PRINT(godot::vformat("GubbinsScope.begin: more than %d scopes open at once on one thread; the deeper ones "
								 "are not recorded.",
				static_cast<int64_t>(ThreadScopes::MAX_DEPTH)));
	}
	if (dropped_spans() > 0 && !reported_dropped_) {
		reported_dropped_ = true;
		WARN_PRINT(godot::vformat("GubbinsScope: a thread finished more than %d scopes in one frame; the rest of that "
								  "frame's are not recorded.",
				static_cast<int64_t>(ThreadScopes::RING_SPANS)));
	}
	if (places_.refusals() > 0 && !reported_threads_) {
		reported_threads_ = true;
		WARN_PRINT(godot::vformat("GubbinsScope: more than %d threads record scopes at once; the scopes of the "
								  "threads past them are not recorded.",
				static_cast<int64_t>(MAX_THREADS)));
	}
	if (notes_ != nullptr && (notes_->changes.overflowed() || notes_->sight.overflowed()) &&
			!notes_overflowed_.exchange(true, std::memory_order_relaxed)) {
		WARN_PRINT(godot::vformat("GubbinsScope: scopes worked for more than %d objects in one frame, or had more than "
								  "%d results to compare; the rest are not noted.",
				static_cast<int64_t>(ScopeSight::MAX_SUBJECTS), static_cast<int64_t>(ChangeNotes::MAX_KEYS)));
	}
}

void ScopeRecorder::report_left_open() {
	const ThreadScopes *main = threads_[0].load(std::memory_order_acquire);
	if (main == nullptr || main->generation() != generation_.load(std::memory_order_relaxed)) {
		return;
	}
	for (std::size_t level = 0; level < main->depth(); ++level) {
		const ScopeId id = main->open_at(level);
		if (reported_open_[id]) {
			continue;
		}
		reported_open_[id] = true;
		const godot::StringName name = name_of(id);
		left_open_.push_back(utf8_of(godot::String(name)));
		ERR_PRINT(godot::vformat("GubbinsScope: the scope \"%s\" was still open as a frame ended; a scope on the main "
								 "thread ends in the frame it began in.",
				name));
	}
}

std::uint64_t ScopeRecorder::dropped_spans() const {
	std::uint64_t dropped = 0;
	for (const std::atomic<ThreadScopes *> &place : threads_) {
		if (const ThreadScopes *scopes = place.load(std::memory_order_acquire)) {
			dropped += scopes->dropped();
		}
	}
	return dropped;
}

godot::Dictionary ScopeRecorder::faults() const {
	std::uint64_t unmatched = 0;
	std::uint64_t too_deep = 0;
	for (const std::atomic<ThreadScopes *> &place : threads_) {
		if (const ThreadScopes *scopes = place.load(std::memory_order_acquire)) {
			unmatched += scopes->unmatched_ends();
			too_deep += scopes->too_deep();
		}
	}
	godot::PackedStringArray open;
	for (const std::string &name : left_open_) {
		open.push_back(string_of(name));
	}
	godot::Dictionary faults;
	faults["unmatched_ends"] = static_cast<int64_t>(unmatched);
	faults["too_deep"] = static_cast<int64_t>(too_deep);
	faults["dropped_spans"] = static_cast<int64_t>(dropped_spans());
	faults["threads_refused"] = static_cast<int64_t>(places_.refusals());
	faults["names_overflowed"] = table_.overflowed();
	faults["notes_overflowed"] = notes_overflowed_.load(std::memory_order_relaxed);
	faults["left_open"] = open;
	return faults;
}

} // namespace gubbins::capture
