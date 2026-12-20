// The Linux reader of the counters: the process's processor time from its own clock; its memory, and the machine's
// processor use, from `/proc`; the GPU's load and the video memory from the kernel's graphics device of the engine's
// adapter (`/sys/class/drm`, as amdgpu gives them) and from the process's DRM clients (`/proc/self/fdinfo`). Each file
// is read into a buffer of a fixed size, the files read every second kept open and read again from their start, and
// every text parsed by the engine-free `proc_text`. A file that cannot be read is a reason a counter has no value,
// never an error.
#include "modules/counters/platform/counters_platform.h"

#include <array>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <ctime>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <dirent.h>
#include <fcntl.h>
#include <sys/types.h>
#include <unistd.h>

#include "modules/counters/logic/cpu_share.h"
#include "modules/counters/logic/proc_text.h"

namespace gubbins::counters {

namespace {

/// The most of a file read: past each file read here but `/proc/stat`, of which only the first line is read.
constexpr std::size_t TEXT_BYTES = 8192;
using TextBuffer = std::array<char, TEXT_BYTES>;

constexpr std::int64_t USEC_PER_SECOND = 1'000'000;

/// The kernel's graphics devices, and the files of a device's that hold its counters.
constexpr const char *DRM_CLASS = "/sys/class/drm";
constexpr const char *GPU_BUSY_FILE = "gpu_busy_percent";
constexpr const char *VRAM_TOTAL_FILE = "mem_info_vram_total";

std::int64_t errno_now() {
	// A failed call that left no errno still failed.
	return errno != 0 ? static_cast<std::int64_t>(errno) : static_cast<std::int64_t>(EIO);
}

/// What reading a file gave: its text (in the buffer it was read into), or the errno of why it could not be read.
struct FileText {
	std::string_view text;
	std::int64_t error = 0;

	bool read() const { return error == 0; }
};

/// The file open as `fd`, from its start, into `buffer`: as much as fits.
FileText read_open(int fd, TextBuffer &buffer) {
	std::size_t filled = 0;
	while (filled < buffer.size()) {
		const ssize_t got = pread(fd, buffer.data() + filled, buffer.size() - filled, static_cast<off_t>(filled));
		if (got < 0) {
			if (errno == EINTR) {
				continue;
			}
			return FileText{ {}, errno_now() };
		}
		if (got == 0) {
			break;
		}
		filled += static_cast<std::size_t>(got);
	}
	return FileText{ std::string_view(buffer.data(), filled), 0 };
}

/// The file `path` (under the folder open as `folder`, or `AT_FDCWD`), opened, read into `buffer` and closed.
FileText read_once(int folder, const char *path, TextBuffer &buffer) {
	const int fd = openat(folder, path, O_RDONLY | O_CLOEXEC);
	if (fd < 0) {
		return FileText{ {}, errno_now() };
	}
	const FileText text = read_open(fd, buffer);
	close(fd);
	return text;
}

/// A file read every second: opened at its first read, kept open, and read again from its start each time (the
/// kernel makes a `/proc` or `/sys` file's text afresh for each read from its start).
class KeptFile {
public:
	KeptFile() = default;
	~KeptFile() { forget(); }
	KeptFile(const KeptFile &) = delete;
	KeptFile &operator=(const KeptFile &) = delete;

	/// The file `path` (under the folder open as `folder`, or `AT_FDCWD`) now, into `buffer`; a file that could not be
	/// read is opened afresh next time.
	FileText read(int folder, const char *path, TextBuffer &buffer) {
		if (fd_ < 0) {
			fd_ = openat(folder, path, O_RDONLY | O_CLOEXEC);
			if (fd_ < 0) {
				return FileText{ {}, errno_now() };
			}
		}
		const FileText text = read_open(fd_, buffer);
		if (!text.read()) {
			forget();
		}
		return text;
	}

	void forget() {
		if (fd_ >= 0) {
			close(fd_);
			fd_ = -1;
		}
	}

private:
	int fd_ = -1;
};

/// Fails `id` in `reading` for a file that could not be read: a driver's file that is not there gives no such figure.
void fail_unread(CounterId id, const FileText &text, bool driver_file, CounterReading &reading) {
	if (driver_file && text.error == ENOENT) {
		reading.fail(id, CounterReason::DRIVER_GIVES_NONE);
	} else {
		reading.fail(id, CounterReason::FILE_UNREADABLE, text.error);
	}
}

/// The private bytes of a `smaps_rollup` text: its clean and dirty private pages.
std::optional<std::int64_t> private_bytes_of(std::string_view smaps_rollup) {
	const std::optional<std::int64_t> clean = find_kib_field(smaps_rollup, "Private_Clean");
	const std::optional<std::int64_t> dirty = find_kib_field(smaps_rollup, "Private_Dirty");
	if (!clean.has_value() || !dirty.has_value() || *dirty > std::numeric_limits<std::int64_t>::max() - *clean) {
		return std::nullopt;
	}
	return *clean + *dirty;
}

/// The time of the clock `id` in microseconds, or nothing, with errno set, where it cannot be read.
std::optional<std::int64_t> clock_usec(clockid_t id) {
	timespec now{};
	if (clock_gettime(id, &now) != 0) {
		return std::nullopt;
	}
	return static_cast<std::int64_t>(now.tv_sec) * USEC_PER_SECOND + static_cast<std::int64_t>(now.tv_nsec) / 1000;
}

std::int64_t clock_ticks_per_second() {
	const long ticks = sysconf(_SC_CLK_TCK);
	return ticks > 0 ? static_cast<std::int64_t>(ticks) : 100;
}

/// Whether `name` is a graphics device's (`card<n>`, not one of its outputs, `card0-DP-1`), with its number.
std::optional<long> card_number(const char *name) {
	const std::string_view text(name);
	if (!text.starts_with("card") || text.size() == 4) {
		return std::nullopt;
	}
	long number = 0;
	for (const char c : text.substr(4)) {
		if (c < '0' || c > '9' || number > 1'000'000) {
			return std::nullopt;
		}
		number = number * 10 + (c - '0');
	}
	return number;
}

/// The kernel's graphics device the engine renders with (`/sys/class/drm/card<n>/device`): the lowest-numbered card
/// of the engine's adapter's vendor, or where none is, the lowest-numbered with a counter's file. Its folder and the
/// files read every second are kept open; its PCI address names its clients in `fdinfo`.
class DrmDevice {
public:
	DrmDevice() = default;
	~DrmDevice() { forget(); }
	DrmDevice(const DrmDevice &) = delete;
	DrmDevice &operator=(const DrmDevice &) = delete;

	/// Finds the device for the engine's adapter vendor `vendor` at the first call for that vendor; false (with why in
	/// `reason`) where none could be.
	bool find(std::wstring_view vendor, TextBuffer &buffer) {
		if (tried_ && vendor == found_for_) {
			return folder_ >= 0;
		}
		forget();
		tried_ = true;
		found_for_.assign(vendor);
		DIR *cards = opendir(DRM_CLASS);
		if (cards == nullptr) {
			reason = CounterReason::NO_DRM_DEVICE;
			status = errno_now();
			return false;
		}
		const std::optional<std::uint32_t> wanted = pci_vendor_of(vendor);
		Candidate of_vendor;
		Candidate with_file;
		while (const dirent *entry = readdir(cards)) {
			const std::optional<long> number = card_number(entry->d_name);
			// A card numbered past the vendor's found is never chosen.
			if (!number.has_value() || of_vendor.better_than(*number)) {
				continue;
			}
			// Room for any entry's name (at most 255 characters) and the folder after it.
			std::array<char, sizeof(dirent::d_name) + 8> path{};
			std::snprintf(path.data(), path.size(), "%s/device", entry->d_name);
			const int device = openat(dirfd(cards), path.data(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
			if (device < 0) {
				continue;
			}
			const FileText vendor_text = read_once(device, "vendor", buffer);
			const std::optional<std::int64_t> card_vendor =
					vendor_text.read() ? parse_sysfs_number(vendor_text.text) : std::nullopt;
			const bool matches = wanted.has_value() && card_vendor.has_value() &&
					*card_vendor == static_cast<std::int64_t>(*wanted);
			const bool has_file = faccessat(device, GPU_BUSY_FILE, R_OK, 0) == 0 ||
					faccessat(device, VRAM_TOTAL_FILE, R_OK, 0) == 0;
			Candidate *slot = matches ? &of_vendor : (has_file ? &with_file : nullptr);
			if (slot == nullptr || slot->better_than(*number)) {
				close(device);
				continue;
			}
			slot->take(*number, device, dirfd(cards), path.data());
		}
		closedir(cards);
		Candidate &chosen = of_vendor.folder >= 0 ? of_vendor : with_file;
		if (chosen.folder < 0) {
			reason = CounterReason::NO_DRM_DEVICE;
			status = 0;
			return false;
		}
		std::swap(folder_, chosen.folder);
		pdev_ = chosen.pdev;
		reason = CounterReason::AVAILABLE;
		status = 0;
		return true;
	}

	/// The device's counters of `mask` into `reading`: its busiest engine and its video memory, and the video memory
	/// the process's clients of it hold.
	void read(CounterMask mask, TextBuffer &buffer, CounterReading &reading) {
		if ((mask & mask_of(CounterId::GPU_LOAD)) != 0) {
			read_number(busy_, GPU_BUSY_FILE, CounterId::GPU_LOAD, buffer, reading);
		}
		if ((mask & mask_of(CounterId::VIDEO_MEMORY_TOTAL)) != 0) {
			read_number(vram_total_, VRAM_TOTAL_FILE, CounterId::VIDEO_MEMORY_TOTAL, buffer, reading);
		}
		if ((mask & mask_of(CounterId::VIDEO_MEMORY_USED)) != 0) {
			read_used(buffer, reading);
		}
	}

	/// Closes the device and forgets it; the next find looks again.
	void forget() {
		busy_.forget();
		vram_total_.forget();
		if (folder_ >= 0) {
			close(folder_);
			folder_ = -1;
		}
		if (fdinfo_ != nullptr) {
			closedir(fdinfo_);
			fdinfo_ = nullptr;
		}
		pdev_.clear();
		found_for_.clear();
		tried_ = false;
	}

	CounterReason reason = CounterReason::AVAILABLE;
	std::int64_t status = 0;

private:
	/// A card found while the devices are walked: its number, its device's folder open, and its PCI address.
	struct Candidate {
		long number = -1;
		int folder = -1;
		std::string pdev;

		Candidate() = default;
		~Candidate() {
			if (folder >= 0) {
				close(folder);
			}
		}
		Candidate(const Candidate &) = delete;
		Candidate &operator=(const Candidate &) = delete;

		/// Whether this is a card numbered below `other`.
		bool better_than(long other) const { return folder >= 0 && number < other; }

		/// Takes the card `card` whose device's folder is open as `device` (its link `path` under the folder `cards`).
		void take(long card, int device, int cards, const char *path) {
			if (folder >= 0) {
				close(folder);
			}
			number = card;
			folder = device;
			std::array<char, 256> link{};
			const ssize_t length = readlinkat(cards, path, link.data(), link.size() - 1);
			pdev.assign(length > 0 ? path_leaf(std::string_view(link.data(), static_cast<std::size_t>(length))) :
									 std::string_view());
		}
	};

	/// The one-number file `name` of the device into `reading`'s `id`, a percent clamped to 0 to 100.
	void read_number(KeptFile &file, const char *name, CounterId id, TextBuffer &buffer, CounterReading &reading) {
		const FileText text = file.read(folder_, name, buffer);
		if (!text.read()) {
			fail_unread(id, text, true, reading);
			return;
		}
		const std::optional<std::int64_t> number = parse_sysfs_number(text.text);
		if (!number.has_value()) {
			reading.fail(id, CounterReason::PARSE_FAILED);
		} else if (id == CounterId::GPU_LOAD) {
			reading.set(id, std::fmin(static_cast<double>(*number), 100.0));
		} else {
			reading.set(id, static_cast<double>(*number));
		}
	}

	/// The video memory of the device the process's DRM clients hold, from each of its open files' `fdinfo`.
	void read_used(TextBuffer &buffer, CounterReading &reading) {
		if (fdinfo_ == nullptr) {
			fdinfo_ = opendir("/proc/self/fdinfo");
			if (fdinfo_ == nullptr) {
				reading.fail(CounterId::VIDEO_MEMORY_USED, CounterReason::FILE_UNREADABLE, errno_now());
				return;
			}
		} else {
			rewinddir(fdinfo_);
		}
		vram_.begin(pdev_);
		const int folder = dirfd(fdinfo_);
		while (const dirent *entry = readdir(fdinfo_)) {
			if (entry->d_name[0] < '0' || entry->d_name[0] > '9') {
				continue;
			}
			// A file closed since the folder was listed is no client now.
			const FileText text = read_once(folder, entry->d_name, buffer);
			if (!text.read()) {
				continue;
			}
			if (const std::optional<DrmClient> client = parse_drm_client(text.text)) {
				vram_.add(*client);
			}
		}
		if (const std::optional<std::int64_t> bytes = vram_.total()) {
			reading.set(CounterId::VIDEO_MEMORY_USED, static_cast<double>(*bytes));
		} else {
			reading.fail(CounterId::VIDEO_MEMORY_USED, CounterReason::DRIVER_GIVES_NONE);
		}
	}

	int folder_ = -1;
	/// The device's PCI address (`0000:03:00.0`), as its clients' `drm-pdev` names it.
	std::string pdev_;
	/// The engine's vendor the device was found for, kept to look again only when it changes.
	std::wstring found_for_;
	bool tried_ = false;
	KeptFile busy_;
	KeptFile vram_total_;
	DIR *fdinfo_ = nullptr;
	DrmVramSum vram_;
};

} // namespace

struct CounterPlatform::State {
	std::int64_t cores = static_cast<std::int64_t>(sysconf(_SC_NPROCESSORS_ONLN));
	ProcessShare process_span;
	MachineShare machine_span;
	KeptFile process_status;
	KeptFile process_smaps;
	KeptFile machine_stat;
	DrmDevice device;
	/// The one buffer every file is read into, one after another.
	TextBuffer buffer{};

	/// From the process's own clock: `/proc/self/stat` gives the same time in whole clock ticks (10 ms), in which a
	/// process that did little over a second reads as none.
	void read_process_cpu(CounterReading &reading) {
		const std::optional<std::int64_t> cpu = clock_usec(CLOCK_PROCESS_CPUTIME_ID);
		const std::optional<std::int64_t> wall = cpu.has_value() ? clock_usec(CLOCK_MONOTONIC) : std::nullopt;
		if (!wall.has_value()) {
			reading.fail(CounterId::PROCESS_CPU, CounterReason::CALL_FAILED, errno_now());
			return;
		}
		const double share = process_span.next(*cpu, *wall, cores);
		if (!std::isnan(share)) {
			reading.set(CounterId::PROCESS_CPU, share);
		} else {
			reading.fail(CounterId::PROCESS_CPU, CounterReason::NOT_READ_YET);
		}
	}

	void read_machine_cpu(CounterReading &reading) {
		const FileText text = machine_stat.read(AT_FDCWD, "/proc/stat", buffer);
		if (!text.read()) {
			fail_unread(CounterId::MACHINE_CPU, text, false, reading);
			return;
		}
		const std::optional<MachineTicks> ticks = parse_machine_ticks(text.text);
		if (!ticks.has_value()) {
			reading.fail(CounterId::MACHINE_CPU, CounterReason::PARSE_FAILED);
			return;
		}
		const double share = machine_span.next(ticks->total, ticks->idle, ticks->iowait);
		if (!std::isnan(share)) {
			reading.set(CounterId::MACHINE_CPU, share);
		} else {
			reading.fail(CounterId::MACHINE_CPU, CounterReason::NOT_READ_YET);
		}
	}

	/// The process's private bytes (`smaps_rollup`'s private pages) or its resident bytes (`status`' `VmRSS`).
	void read_process_memory(CounterId id, CounterReading &reading) {
		const bool resident = id == CounterId::PROCESS_RESIDENT;
		const FileText text = resident ? process_status.read(AT_FDCWD, "/proc/self/status", buffer) :
										 process_smaps.read(AT_FDCWD, "/proc/self/smaps_rollup", buffer);
		if (!text.read()) {
			fail_unread(id, text, false, reading);
			return;
		}
		const std::optional<std::int64_t> bytes =
				resident ? find_kib_field(text.text, "VmRSS") : private_bytes_of(text.text);
		if (bytes.has_value()) {
			reading.set(id, static_cast<double>(*bytes));
		} else {
			reading.fail(id, CounterReason::PARSE_FAILED);
		}
	}

	/// Finds the engine's graphics device for the device counters of `mask`; false, with each of them failed, where
	/// it could not be.
	bool find_device(CounterMask mask, const CounterRequest &request, CounterReading &reading) {
		if (request.adapter_name.empty()) {
			reading.fail_all(mask, CounterReason::NO_RENDERING_ADAPTER);
			return false;
		}
		if (!device.find(request.adapter_vendor, buffer)) {
			reading.fail_all(mask, device.reason, device.status);
			return false;
		}
		return true;
	}

	void close() {
		process_status.forget();
		process_smaps.forget();
		machine_stat.forget();
		device.forget();
	}
};

CounterPlatform::CounterPlatform() : state_(std::make_unique<State>()) {}

CounterPlatform::~CounterPlatform() {
	close();
}

void CounterPlatform::read(const CounterRequest &request, CounterReading &reading) {
	State &state = *state_;
	const CounterMask mask = request.mask;
	if ((mask & mask_of(CounterId::PROCESS_CPU)) != 0) {
		state.read_process_cpu(reading);
	}
	if ((mask & mask_of(CounterId::MACHINE_CPU)) != 0) {
		state.read_machine_cpu(reading);
	}
	for (const CounterId id : { CounterId::PROCESS_PRIVATE, CounterId::PROCESS_RESIDENT }) {
		if ((mask & mask_of(id)) != 0) {
			state.read_process_memory(id, reading);
		}
	}
	// Linux gives no budget of a process's video memory.
	if ((mask & mask_of(CounterId::VIDEO_MEMORY_BUDGET)) != 0) {
		reading.fail(CounterId::VIDEO_MEMORY_BUDGET, CounterReason::NOT_ON_PLATFORM);
	}
	const CounterMask device_mask = mask & ADAPTER_COUNTERS & ~mask_of(CounterId::VIDEO_MEMORY_BUDGET);
	if (device_mask != 0 && state.find_device(device_mask, request, reading)) {
		state.device.read(device_mask, state.buffer, reading);
	}
}

void CounterPlatform::close() {
	state_->close();
}

std::int64_t private_bytes_now() {
	TextBuffer buffer;
	const FileText text = read_once(AT_FDCWD, "/proc/self/smaps_rollup", buffer);
	const std::optional<std::int64_t> bytes = text.read() ? private_bytes_of(text.text) : std::nullopt;
	return bytes.value_or(-1);
}

ProcessUse read_process(std::int64_t pid) {
	ProcessUse use;
	if (pid <= 0 || pid > static_cast<std::int64_t>(std::numeric_limits<pid_t>::max())) {
		use.reason = CounterReason::CALL_FAILED;
		use.status = EINVAL;
		return use;
	}
	TextBuffer buffer;
	std::array<char, 48> path{};
	std::snprintf(path.data(), path.size(), "/proc/%lld/stat", static_cast<long long>(pid));
	const FileText stat = read_once(AT_FDCWD, path.data(), buffer);
	if (!stat.read()) {
		use.reason = CounterReason::FILE_UNREADABLE;
		use.status = stat.error;
		return use;
	}
	const std::optional<ProcessTicks> ticks = parse_process_ticks(stat.text);
	if (!ticks.has_value()) {
		use.reason = CounterReason::PARSE_FAILED;
		return use;
	}
	std::snprintf(path.data(), path.size(), "/proc/%lld/io", static_cast<long long>(pid));
	const FileText io = read_once(AT_FDCWD, path.data(), buffer);
	if (!io.read()) {
		use.reason = CounterReason::FILE_UNREADABLE;
		use.status = io.error;
		return use;
	}
	const std::optional<KeyedNumber> reads = find_keyed_number(io.text, "syscr");
	const std::optional<KeyedNumber> writes = find_keyed_number(io.text, "syscw");
	if (!reads.has_value() || !writes.has_value()) {
		use.reason = CounterReason::PARSE_FAILED;
		return use;
	}
	use.processor_seconds = static_cast<double>(ticks->total()) / static_cast<double>(clock_ticks_per_second());
	use.operations = reads->number + writes->number;
	use.reason = CounterReason::AVAILABLE;
	return use;
}

} // namespace gubbins::counters
