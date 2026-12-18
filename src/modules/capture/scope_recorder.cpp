#include "modules/capture/scope_recorder.h"

#include <algorithm>

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/array.hpp>

#include "core/gubbins_probes.h"
#include "core/text.h"
#include "modules/capture/scope_calls.h"

namespace gubbins::capture {

namespace {

/// The recorder while the module runs: read on any thread, so a thread ending after it is gone touches nothing.
std::atomic<ScopeRecorder *> running_recorder{ nullptr };

int64_t now_usec() {
	return static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec());
}

/// The engine's own data behind `name`: one for each text, the same on every thread, so it keys the intern table with
/// no string compared (null for the empty name).
const void *key_of(const godot::StringName &name) {
	return *reinterpret_cast<const void *const *>(name._native_ptr());
}

/// The calling thread's place in the recording, given back as the thread ends.
struct ThreadPlace {
	ThreadScopes *scopes = nullptr;
	/// Whether every place was taken when it asked: it records nothing.
	bool refused = false;

	ThreadPlace() = default;
	ThreadPlace(const ThreadPlace &) = delete;
	ThreadPlace &operator=(const ThreadPlace &) = delete;
	~ThreadPlace() {
		if (scopes != nullptr) {
			if (ScopeRecorder *recorder = running_recorder.load(std::memory_order_acquire)) {
				recorder->release_thread(scopes);
			}
		}
	}
};

thread_local ThreadPlace this_thread;

} // namespace

void begin_recorded(const godot::StringName &name) {
	if (ScopeRecorder *recorder = running_recorder.load(std::memory_order_acquire)) {
		recorder->begin(name);
	}
}

void end_recorded() {
	if (ScopeRecorder *recorder = running_recorder.load(std::memory_order_acquire)) {
		recorder->end();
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
	sinks_.reserve(8);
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
}

void ScopeRecorder::add_sink(ScopeSink *sink) {
	ERR_FAIL_NULL(sink);
	if (std::find(sinks_.begin(), sinks_.end(), sink) == sinks_.end()) {
		sinks_.push_back(sink);
	}
}

void ScopeRecorder::remove_sink(ScopeSink *sink) {
	const auto found = std::find(sinks_.begin(), sinks_.end(), sink);
	if (found == sinks_.end()) {
		return;
	}
	if (telling_sinks_) {
		*found = nullptr;
	} else {
		sinks_.erase(found);
	}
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
	if (const std::optional<ScopeId> found = table_.find(key)) {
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
	if (this_thread.scopes != nullptr || this_thread.refused) {
		return this_thread.scopes;
	}
	godot::OS *os = godot::OS::get_singleton();
	const bool main = os->get_thread_caller_id() == os->get_main_thread_id();
	const std::lock_guard<std::mutex> lock(threads_mutex_);
	std::size_t place = MAX_THREADS;
	if (main) {
		place = places_[0].taken ? MAX_THREADS : 0;
	} else {
		for (std::size_t index = 1; index < MAX_THREADS; ++index) {
			if (!places_[index].taken) {
				place = index;
				break;
			}
		}
	}
	if (place == MAX_THREADS) {
		this_thread.refused = true;
		threads_refused_.fetch_add(1, std::memory_order_relaxed);
		return nullptr;
	}
	Place &taken = places_[place];
	if (taken.scopes == nullptr) {
		taken.scopes = std::make_unique<ThreadScopes>();
		threads_[place].store(taken.scopes.get(), std::memory_order_release);
	}
	taken.taken = true;
	this_thread.scopes = taken.scopes.get();
	return this_thread.scopes;
}

void ScopeRecorder::release_thread(ThreadScopes *scopes) {
	// On the ending thread, its producer: what it left open is forgotten before another thread takes its place.
	scopes->restart(0);
	const std::lock_guard<std::mutex> lock(threads_mutex_);
	for (Place &place : places_) {
		if (place.scopes.get() == scopes) {
			place.taken = false;
		}
	}
}

void ScopeRecorder::begin(const godot::StringName &name) {
	ThreadScopes *scopes = thread_scopes();
	if (scopes == nullptr) {
		return;
	}
	const std::uint32_t generation = generation_.load(std::memory_order_acquire);
	if (scopes->generation() != generation) {
		scopes->restart(generation);
	}
	const ScopeId id = id_of(name);
	scopes->begin(id, now_usec());
}

void ScopeRecorder::end() {
	// A thread that has no place began no scope while recording: its end closes one begun before, and is passed over.
	ThreadScopes *scopes = this_thread.scopes;
	if (scopes == nullptr) {
		return;
	}
	const std::uint32_t generation = generation_.load(std::memory_order_acquire);
	if (scopes->generation() != generation) {
		scopes->restart(generation);
	}
	scopes->end(now_usec());
}

void ScopeRecorder::frame_timed(const logic::FrameParts &frame, const logic::FrameMarks &marks) {
	if (starting_) {
		// The recording starts as a frame ends, so its first frame is whole and no scope is open across its start on
		// the main thread. A span of an earlier recording still in a ring is passed over by its generation.
		starting_ = false;
		generation_.store(generation_.load(std::memory_order_relaxed) + 1, std::memory_order_release);
		recording.store(true, std::memory_order_release);
		return;
	}
	if (!recording.load(std::memory_order_relaxed)) {
		return;
	}
	telling_sinks_ = true;
	drain();
	report_faults();
	report_left_open();
	windows_.push(totals_);
	for (std::size_t index = 0; index < sinks_.size(); ++index) {
		if (ScopeSink *sink = sinks_[index]) {
			sink->scope_frame(frame, marks, totals_);
		}
	}
	telling_sinks_ = false;
	std::erase(sinks_, nullptr);
	totals_.clear();
}

void ScopeRecorder::drain() {
	const std::uint32_t generation = generation_.load(std::memory_order_relaxed);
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
			totals_.add(span);
			for (std::size_t index = 0; index < sinks_.size(); ++index) {
				if (ScopeSink *sink = sinks_[index]) {
					sink->scope_span(span, thread);
				}
			}
		});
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
	if (threads_refused_.load(std::memory_order_relaxed) > 0 && !reported_threads_) {
		reported_threads_ = true;
		WARN_PRINT(godot::vformat("GubbinsScope: more than %d threads record scopes at once; the scopes of the "
								  "threads past them are not recorded.",
				static_cast<int64_t>(MAX_THREADS)));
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
	faults["threads_refused"] = static_cast<int64_t>(threads_refused_.load(std::memory_order_relaxed));
	faults["names_overflowed"] = table_.overflowed();
	faults["left_open"] = open;
	return faults;
}

} // namespace gubbins::capture
