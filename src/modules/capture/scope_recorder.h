#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "core/gubbins_sampler.h"
#include "core/logic/listener_list.h"
#include "core/logic/probe_counts.h"
#include "modules/capture/logic/own_time.h"
#include "modules/capture/logic/pending_watches.h"
#include "modules/capture/logic/scope_names.h"
#include "modules/capture/logic/scope_notes.h"
#include "modules/capture/logic/scope_span.h"
#include "modules/capture/logic/scope_totals.h"
#include "modules/capture/logic/thread_places.h"
#include "modules/capture/logic/thread_scopes.h"
#include "modules/capture/scope_sight.h"

namespace gubbins::capture {

/// A reader of the recorded scopes (a capture, a hitch recorder): told of each span as the main thread drains it, then
/// of the frame it finished in, once a frame, on the main thread.
class ScopeSink {
public:
	virtual ~ScopeSink() = default;
	/// A span finished in the frame closing now, on the recording thread `thread` (0 the main thread's).
	virtual void scope_span(const ScopeSpan &span, std::uint8_t thread) = 0;
	/// The frame just closed: its parts, where they lay, and its scopes' totals (every span told before it).
	virtual void scope_frame(
			const logic::FrameParts &frame, const logic::FrameMarks &marks, const ScopeTotals &totals) = 0;

protected:
	ScopeSink() = default;
	ScopeSink(const ScopeSink &) = default;
	ScopeSink &operator=(const ScopeSink &) = default;
};

/// The cost scopes' recording, one for the library while the capture module runs: the intern table of the names, each
/// thread's stack and ring of spans, and the switch (`recording`) a scope tests first, so that past its call it costs
/// one branch while nothing holds the recording.
///
/// Its holders (a capture, a figure holder that reads a scope figure, a hitch recorder) hold it through `acquire` and
/// `release`, reference-counted as a probe is: the first holds the sampler and starts the recording at the next frame's
/// end, so no frame is recorded in part; the last stops it at once and lets the sampler go. While it records, the main
/// thread drains every thread's ring once a frame, as the sampler closes the frame (never a clock of its own), into the
/// frame's totals, the scope figures' windows and each sink.
///
/// What a call noted (its object, its result) is worked out in that drain, and only for a name whose note figures are
/// watched (`ScopeWindows::notes_watched`): whether its object was seen (`ScopeSight`) and whether its result changed
/// (`ChangeNotes`). Their tables are made as the first such figure is held and let go with the last, so a recording
/// nothing reads notes from has none.
///
/// Each thread is given a place, and its stack and ring with it, the first time it begins a scope while recording, up to
/// `MAX_THREADS` threads at once; the main thread's is always the first. A thread that ends gives its place back, and a
/// thread refused for want of one asks again once a place has been given back. A scope takes a lock only there (a
/// thread's first scope, or a refused thread's first after a place is given back) and as a name is begun for the first
/// time while the intern table still keeps new names (`ScopeNames`); it allocates only as a place's stack and ring are
/// first made. Faults are counted, never fatal, and each kind is reported once (a scope left open as a frame ends on the
/// main thread, once a name).
class ScopeRecorder : public FrameListener {
public:
	static constexpr std::size_t MAX_THREADS = 64;
	/// The name the names past the table's capacity are counted under.
	static constexpr const char *OVERFLOW_NAME = "(other scopes)";

	/// The recorder, while the capture module runs (null otherwise).
	static ScopeRecorder *get();
	/// Makes the recorder as the capture module starts, and lets it go as the library unloads.
	static void start_module();
	static void shut_down();

	ScopeRecorder();
	~ScopeRecorder() override;
	ScopeRecorder(const ScopeRecorder &) = delete;
	ScopeRecorder &operator=(const ScopeRecorder &) = delete;

	/// Holds the recording; the first holder starts it at the next frame's end. On the main thread.
	void acquire();
	/// Lets go of the recording; the last holder stops it at once.
	void release();
	bool is_held() const { return holders_.on(); }

	/// Tells `sink` of every span and frame recorded until it is removed. One may be added or removed while the sinks
	/// are being told (by a sink itself); one removed then is never told again (`logic::ListenerList`).
	void add_sink(ScopeSink *sink);
	void remove_sink(ScopeSink *sink);

	/// The id of the name `name`, interned if it is new: any thread.
	ScopeId id_of(const godot::StringName &name);
	/// The id of the name `name` if it is interned, never interning it.
	std::optional<ScopeId> find_id(const godot::StringName &name) const;
	/// The name of `id` (`OVERFLOW_NAME` for the shared id), on any thread once the id is known.
	godot::StringName name_of(ScopeId id) const;
	/// Every name interned, by id.
	godot::PackedStringArray names() const;
	/// Every id's name, as an export writes it (`OVERFLOW_SCOPE`'s included).
	std::vector<std::string> names_utf8() const;
	/// Each recording thread's name, by its place (the main thread first), as an export writes it.
	std::vector<std::string> thread_names() const;

	/// Whether a scope begun under `name` has, or could be given, an id of its own: false for one past the table's
	/// capacity. It never interns the name.
	bool can_name(const godot::StringName &name) const;

	/// Watches the scope `name` for a reader of its figures, its notes too where `with_notes`, from the frame a scope
	/// first begins under it: the name is never interned for it. The reader keeps `name` alive until it takes the watch
	/// back (`unwatch`, given alike). On the main thread.
	void watch(const godot::StringName &name, bool with_notes);
	void unwatch(const godot::StringName &name, bool with_notes);
	/// The rolling windows the scope figures read; on the main thread.
	const ScopeWindows &windows() const { return windows_; }

	/// The faults counted since the module started, every thread's together: `unmatched_ends`, `too_deep`,
	/// `dropped_spans`, `threads_refused` (the times a thread found every place taken), `names_overflowed` (a bool),
	/// `notes_overflowed` (a bool: a frame had more objects, or the scopes more results to compare, than there is room for) and `left_open` (the names
	/// left open as a frame ended on the main thread).
	godot::Dictionary faults() const;
	/// Spans dropped by full rings so far, every thread's together.
	std::uint64_t dropped_spans() const;

	/// The calls of a scope past the switch, on any thread: its begin for the object of the instance id `subject` (0 for
	/// none), its count of elements, its end, and its end at `usec` with the hash of its result.
	void begin(const godot::StringName &name, std::uint64_t subject);
	void elements(std::int64_t count);
	void end();
	void end_with(std::int64_t usec, std::uint32_t result_hash);

	void frame_timed(const logic::FrameParts &frame, const logic::FrameMarks &marks) override;

	/// Gives the calling thread's place (`standing`) back as it ends, forgetting what its `scopes` left open.
	void release_thread(ThreadScopes &scopes, ThreadPlaces::Standing &standing);

private:
	/// The calling thread's stack and ring, made on its first scope (null while it has no place).
	ThreadScopes *thread_scopes();
	/// The calling thread's stack and ring for an end, started on the recording now if it was on another; null where it
	/// has no place.
	ThreadScopes *ending_scopes();
	/// The id a key stands for, interning `name` where it is new.
	ScopeId intern(const godot::StringName &name, const void *key);
	void drain();
	/// What the drain works out for `span`, of a name whose notes are watched.
	SpanNotes notes_of(const ScopeSpan &span);
	void report_faults();
	void report_left_open();

	ScopeNames table_;
	/// The names by id, and every key the table keeps (what it stands for kept alive, so its key is never reused).
	std::array<godot::StringName, ScopeNames::MAX_NAMES> names_;
	std::array<godot::StringName, ScopeNames::MAX_KEYS> keys_;

	ThreadPlaces places_{ MAX_THREADS };
	/// Each place's stack and ring (0 the main thread's), made by the first thread to hold it and published, then kept
	/// for the next.
	std::array<std::atomic<ThreadScopes *>, MAX_THREADS> threads_{};
	std::array<std::unique_ptr<ThreadScopes>, MAX_THREADS> made_;

	/// The recording now: a span of another is passed over.
	std::atomic<std::uint32_t> generation_{ 0 };
	logic::ProbeCount holders_;
	bool starting_ = false;
	godot::Ref<GubbinsSampler> sampler_;

	/// What the drain works the notes out in: the last result of each call, and the objects judged this frame.
	struct Notes {
		ChangeNotes changes;
		ScopeSight sight;
	};

	ScopeTotals totals_;
	/// The main thread's scopes ended inside one still open.
	OwnTimes own_times_;
	ScopeWindows windows_;
	PendingWatches pending_;
	/// Made while a reader holds a note figure.
	logic::ProbeCount note_readers_;
	std::unique_ptr<Notes> notes_;
	logic::ListenerList<ScopeSink> sinks_{ 8 };

	// What has been reported, so each kind is reported once.
	std::array<bool, SCOPE_IDS> reported_open_{};
	std::vector<std::string> left_open_;
	std::atomic<bool> reported_overflow_{ false };
	std::atomic<bool> reported_empty_{ false };
	/// Whether the notes ran out of room, which is reported as it is set.
	std::atomic<bool> notes_overflowed_{ false };
	bool reported_unmatched_ = false;
	bool reported_too_deep_ = false;
	bool reported_dropped_ = false;
	bool reported_threads_ = false;
};

} // namespace gubbins::capture
