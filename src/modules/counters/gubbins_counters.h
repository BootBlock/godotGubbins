#pragma once

#include <cstdint>

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/core/binder_common.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gubbins {

/// The machine's and the process's counters (the counters module): the process's and the machine's processor use,
/// the process's private and resident memory, the GPU's load and the video memory, each a figure `counter.<id>` read
/// once a second on a worker thread of the module's own, and only while a board or a rule holds it. A counter that
/// has no value says why, as a fixed reason (`Reason`) and a text in the player's language that never names a path or
/// a device. Also the process's private bytes now, for a check of allocations, and another process's processor time.
///
/// While the module does not run, every counter has no value, for `REASON_MODULE_OFF`, and nothing is read.
class GubbinsCounters : public godot::Object {
	GDCLASS(GubbinsCounters, godot::Object)

protected:
	static void _bind_methods();

public:
	/// Why a counter has no value. The same order and meaning as `counters::CounterReason` (asserted).
	enum Reason {
		REASON_AVAILABLE,
		REASON_NOT_READ_YET,
		REASON_PLATFORM_UNSUPPORTED,
		REASON_MODULE_OFF,
		REASON_LIBRARY_MISSING,
		REASON_INTERFACE_MISSING,
		REASON_COUNTER_MISSING,
		REASON_CALL_FAILED,
		REASON_NO_ADAPTER_MATCH,
		REASON_NO_RENDERING_ADAPTER,
		REASON_DRIVER_GIVES_NONE,
		REASON_NO_DRM_DEVICE,
		REASON_FILE_UNREADABLE,
		REASON_PARSE_FAILED,
		REASON_NOT_ON_PLATFORM,
	};

	/// The id of every counter (`counter.process_cpu` and the rest), whether or not the module runs.
	static godot::PackedStringArray get_ids();
	/// Whether the counter `id` has a value now. The main thread, as every call here but `private_bytes_now` and
	/// `heap_bytes_now`.
	static bool is_available(const godot::String &id);
	/// The counter `id`'s value now (in percent or bytes, as its figure), or NAN where it has none.
	static double get_value(const godot::String &id);
	/// Why the counter `id` has no value now, a `Reason` (`REASON_AVAILABLE` where it has one), or -1 for an id that
	/// is not a counter's.
	static int64_t get_reason_code(const godot::String &id);
	/// Why the counter `id` has no value now, in the player's language (empty where it has one, or for an id that is
	/// not a counter's): never a path or a device's name, and the platform's status where a call failed.
	static godot::String get_reason(const godot::String &id);

	/// The process's private bytes now, or -1 where the platform cannot say or the module does not run: any thread,
	/// and it pays the platform's call where it is.
	static int64_t private_bytes_now();
	/// The bytes that the C runtimes' heaps have allocated now (the engine's and this library's), or -1 where the
	/// platform has no such count or the module does not run. Any thread. It walks every block of the heaps, and other
	/// threads may wait to allocate while it does: for a leak check, never for each frame.
	static int64_t heap_bytes_now();
	/// The process `pid`'s processor time (user and kernel) and I/O operations of all time: `processor_seconds` (a
	/// float, -1.0 where unread), `operations` (-1 where unread) and `reason` (empty where read, else why not, as
	/// `get_reason` writes it). The main thread (its reason is translated), and it pays the platform's calls.
	static godot::Dictionary read_process(int64_t pid);

	/// Whether the counters' worker thread has started (by the first read a held counter asked for).
	static bool is_reader_running();
	/// The reads the worker has finished since the library loaded.
	static int64_t get_read_count();
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsCounters::Reason);
