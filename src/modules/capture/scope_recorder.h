#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "core/gubbins_sampler.h"
#include "core/logic/probe_counts.h"
#include "modules/capture/logic/scope_names.h"
#include "modules/capture/logic/scope_span.h"
#include "modules/capture/logic/scope_totals.h"
#include "modules/capture/logic/thread_scopes.h"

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
/// thread's stack and ring of spans, and the switch (`recording`) that makes a scope cost one branch while nothing
/// holds it.
///
/// Its holders (a capture, a figure holder that reads a scope figure, a hitch recorder) hold it through `acquire` and
/// `release`, reference-counted as a probe is: the first holds the sampler and starts the recording at the next frame's
/// end, so no frame is recorded in part; the last stops it at once and lets the sampler go. While it records, the main
/// thread drains every thread's ring once a frame, as the sampler closes the frame (never a clock of its own), into the
/// frame's totals, the scope figures' windows and each sink.
///
/// Each thread is given its stack and ring the first time it begins a scope while recording (the only lock and
/// allocation a thread's scopes take), up to `MAX_THREADS` threads at once; the main thread's is always the first. A
/// thread that ends gives its place to the next. Faults are counted, never fatal, and each kind is reported once (a
/// scope left open as a frame ends on the main thread, once a name).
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
	/// are being told (by a sink itself); one removed then is never told again.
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

	/// The rolling windows the scope figures read; on the main thread.
	ScopeWindows &windows() { return windows_; }

	/// The faults counted since the module started, every thread's together: `unmatched_ends`, `too_deep`,
	/// `dropped_spans`, `threads_refused`, `names_overflowed` (a bool) and `left_open` (the names left open as a frame
	/// ended on the main thread).
	godot::Dictionary faults() const;
	/// Spans dropped by full rings so far, every thread's together.
	std::uint64_t dropped_spans() const;

	/// A begin and an end past the switch, on any thread.
	void begin(const godot::StringName &name);
	void end();

	void frame_timed(const logic::FrameParts &frame, const logic::FrameMarks &marks) override;

	/// Gives the calling thread's place back as it ends.
	void release_thread(ThreadScopes *scopes);

private:
	/// The calling thread's stack and ring, made on its first scope (null when every place is taken).
	ThreadScopes *thread_scopes();
	/// The id a key stands for, interning `name` where it is new.
	ScopeId intern(const godot::StringName &name, const void *key);
	void drain();
	void report_faults();
	void report_left_open();

	struct Place {
		std::unique_ptr<ThreadScopes> scopes;
		/// Whether a living thread has it.
		bool taken = false;
	};

	ScopeNames table_;
	/// The names by id, and every key the table keeps (what it stands for kept alive, so its key is never reused).
	std::array<godot::StringName, ScopeNames::MAX_NAMES> names_;
	std::array<godot::StringName, ScopeNames::MAX_KEYS> keys_;

	/// Each thread's stack and ring by place (0 the main thread's), published once made.
	std::array<std::atomic<ThreadScopes *>, MAX_THREADS> threads_{};
	std::array<Place, MAX_THREADS> places_;
	mutable std::mutex threads_mutex_;

	/// The recording now: a span of another is passed over.
	std::atomic<std::uint32_t> generation_{ 0 };
	logic::ProbeCount holders_;
	bool starting_ = false;
	godot::Ref<GubbinsSampler> sampler_;

	ScopeTotals totals_;
	ScopeWindows windows_;
	std::vector<ScopeSink *> sinks_;
	bool telling_sinks_ = false;

	// What has been reported, so each kind is reported once.
	std::array<bool, SCOPE_IDS> reported_open_{};
	std::vector<std::string> left_open_;
	std::atomic<bool> reported_overflow_{ false };
	std::atomic<bool> reported_empty_{ false };
	std::atomic<std::uint32_t> threads_refused_{ 0 };
	bool reported_unmatched_ = false;
	bool reported_too_deep_ = false;
	bool reported_dropped_ = false;
	bool reported_threads_ = false;
};

} // namespace gubbins::capture
