#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace gubbins::counters {

/// The texts Linux's `/proc` and `/sys` files hold, read without the engine or the platform: the Linux reader reads
/// each file into a buffer of a fixed size and hands its text here. A text a full buffer cut short is never misread:
/// a field counts only where its line ends, or where a separator follows its number, so a cut field reads as missing.

/// A process's processor time of all time from its `/proc/<pid>/stat`, in clock ticks (`sysconf(_SC_CLK_TCK)`).
struct ProcessTicks {
	std::int64_t user = 0;
	std::int64_t system = 0;

	std::int64_t total() const { return user + system; }
};

/// The user and system time (fields 14 and 15) of a `/proc/<pid>/stat` text, or nothing where it is not in that form.
/// The process's name (field 2, in parentheses) may hold spaces and parentheses: the fields are counted from its last
/// `)`.
std::optional<ProcessTicks> parse_process_ticks(std::string_view text);

/// The number of the line `<key>:<blanks><number>[ <unit>]` in a text of such lines (`/proc/<pid>/status`,
/// `smaps_rollup`, `io`, a DRM `fdinfo`), with its unit; nothing where no whole line has the key or its value is not a
/// number.
struct KeyedNumber {
	std::int64_t number = 0;
	std::string_view unit;
};
std::optional<KeyedNumber> find_keyed_number(std::string_view text, std::string_view key);

/// The bytes of the line `<key>: <number> kB` (a `status` or `smaps_rollup` field, in KiB), or nothing where the line
/// is missing, not a number, or in another unit.
std::optional<std::int64_t> find_kib_field(std::string_view text, std::string_view key);

/// A memory size of a DRM `fdinfo` line (`<number>`, `<number> KiB` or `<number> MiB`), in bytes; nothing for another
/// unit or a size past 64 bits.
std::optional<std::int64_t> drm_memory_bytes(const KeyedNumber &value);

/// The machine's processor time of all time from the `cpu` line that opens `/proc/stat`, in clock ticks: the total
/// (user, nice, system, idle, I/O wait, interrupts, soft interrupts and steal; the guests are in the user time
/// already), the idle and the I/O wait.
struct MachineTicks {
	std::int64_t total = 0;
	std::int64_t idle = 0;
	std::int64_t iowait = 0;
};

/// The `cpu` line of a `/proc/stat` text, or nothing where its first line is not one, is cut short or has fewer than
/// the five fields through the I/O wait.
std::optional<MachineTicks> parse_machine_ticks(std::string_view text);

/// The number a one-value `/sys` file holds (`42\n`, or `0x1002\n` in hexadecimal), or nothing where it holds no
/// whole number.
std::optional<std::int64_t> parse_sysfs_number(std::string_view text);

/// What a DRM file's `fdinfo` says of its client: its id, the PCI address of its device (`drm-pdev`, empty where
/// the driver gives none) and the video memory it holds (`drm-memory-vram`, or the newer `drm-resident-vram`).
struct DrmClient {
	std::uint64_t id = 0;
	std::string_view pdev;
	std::optional<std::int64_t> vram_bytes;
};

/// The client an `fdinfo` text names, or nothing where it names none (a file that is no DRM file, a text cut before
/// its `drm-client-id`). A views into `text`.
std::optional<DrmClient> parse_drm_client(std::string_view text);

/// The video memory the process's DRM clients of one device hold, from every `fdinfo` of the process: a client open
/// through several files (a duplicated descriptor) is counted once, by its id. Its room is kept between readings, so a
/// reading allocates only past the most clients seen.
class DrmVramSum {
public:
	/// Starts a reading of the device at the PCI address `pdev` (a view kept until the next `begin`).
	void begin(std::string_view pdev);
	/// Adds `client` where it is of the device (a client that names no device is taken to be of it) and not already
	/// counted.
	void add(const DrmClient &client);
	/// The bytes of the clients added, or nothing where none of them gave its video memory.
	std::optional<std::int64_t> total() const;
	/// The distinct clients of the device added.
	std::size_t clients() const { return seen_.size(); }

private:
	std::string_view pdev_;
	std::vector<std::uint64_t> seen_;
	std::int64_t bytes_ = 0;
	bool any_vram_ = false;
};

/// The PCI vendor id of the engine's adapter vendor's name (`RenderingServer.get_video_adapter_vendor`: Vulkan's
/// "AMD", "NVIDIA", "Intel", or OpenGL's "NVIDIA Corporation", "Intel Open Source Technology Center"), by a word of it,
/// or nothing for a name it does not know (a software renderer's).
std::optional<std::uint32_t> pci_vendor_of(std::wstring_view vendor);

/// The last part of a path (`../../../0000:03:00.0` gives `0000:03:00.0`), a view into it.
std::string_view path_leaf(std::string_view path);

} // namespace gubbins::counters
