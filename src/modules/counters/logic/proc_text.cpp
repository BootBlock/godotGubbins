#include "modules/counters/logic/proc_text.h"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <limits>
#include <utility>

namespace gubbins::counters {

namespace {

using logic::find_keyed_text;
using logic::is_blank;
using logic::KIB;
using logic::MIB;
using logic::scaled;
using logic::whole_number;
using logic::without_blanks;

/// The words of `text`: its runs of ASCII letters and digits, lowercased, each at most `N` characters (a longer word is
/// skipped, as no word it is compared with is that long).
template <std::size_t N, typename Visit>
void for_each_word(std::wstring_view text, Visit &&visit) {
	std::array<char, N> word{};
	std::size_t length = 0;
	bool too_long = false;
	const auto finish = [&]() {
		if (length > 0 && !too_long) {
			visit(std::string_view(word.data(), length));
		}
		length = 0;
		too_long = false;
	};
	for (const wchar_t c : text) {
		const bool letter = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9');
		if (!letter) {
			finish();
			continue;
		}
		if (length == N) {
			too_long = true;
			continue;
		}
		const wchar_t lower = c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c - L'A' + L'a') : c;
		word[length++] = static_cast<char>(lower);
	}
	finish();
}

/// The PCI vendor ids of the vendors' names a renderer gives, by a word of the name.
constexpr std::array<std::pair<std::string_view, std::uint32_t>, 7> PCI_VENDORS{ {
		{ "amd", 0x1002 },
		{ "ati", 0x1002 },
		{ "nvidia", 0x10DE },
		{ "intel", 0x8086 },
		{ "qualcomm", 0x5143 },
		{ "arm", 0x13B5 },
		{ "imgtec", 0x1010 },
} };

} // namespace

std::optional<ProcessTicks> parse_process_ticks(std::string_view text) {
	// The fields after the name, from the state (field 3): the user time is the twelfth of them, the system time the
	// thirteenth.
	constexpr std::size_t USER_FIELD = 11;
	constexpr std::size_t SYSTEM_FIELD = 12;
	const std::size_t name_end = text.rfind(')');
	if (name_end == std::string_view::npos) {
		return std::nullopt;
	}
	std::string_view rest = text.substr(name_end + 1);
	ProcessTicks ticks;
	for (std::size_t field = 0; field <= SYSTEM_FIELD; ++field) {
		while (!rest.empty() && is_blank(rest.front())) {
			rest.remove_prefix(1);
		}
		const std::size_t end = rest.find_first_of(" \t\n");
		// A field the text ends inside may have been cut short.
		if (rest.empty() || end == std::string_view::npos) {
			return std::nullopt;
		}
		if (field == USER_FIELD || field == SYSTEM_FIELD) {
			const std::optional<std::int64_t> value = whole_number(rest.substr(0, end));
			if (!value.has_value()) {
				return std::nullopt;
			}
			(field == USER_FIELD ? ticks.user : ticks.system) = *value;
		}
		rest.remove_prefix(end);
	}
	return ticks;
}

std::optional<std::int64_t> drm_memory_bytes(const KeyedNumber &value) {
	if (value.unit.empty()) {
		return value.number;
	}
	if (value.unit == "KiB") {
		return scaled(value.number, KIB);
	}
	if (value.unit == "MiB") {
		return scaled(value.number, MIB);
	}
	return std::nullopt;
}

std::optional<MachineTicks> parse_machine_ticks(std::string_view text) {
	// user, nice, system, idle, iowait, irq, softirq, steal; the guests after them are counted in the user time.
	constexpr std::size_t SUMMED = 8;
	constexpr std::size_t IDLE = 3;
	constexpr std::size_t IOWAIT = 4;
	const std::size_t end = text.find('\n');
	if (end == std::string_view::npos || !text.starts_with("cpu") || text.size() < 4 || !is_blank(text[3])) {
		return std::nullopt;
	}
	std::string_view rest = text.substr(3, end - 3);
	std::array<std::int64_t, SUMMED> fields{};
	std::size_t count = 0;
	while (count < SUMMED) {
		rest = without_blanks(rest);
		if (rest.empty()) {
			break;
		}
		const std::size_t stop = std::min(rest.find_first_of(" \t"), rest.size());
		const std::optional<std::int64_t> value = whole_number(rest.substr(0, stop));
		// A field past what a sum of eight can hold is no counter of time.
		if (!value.has_value() || *value > std::numeric_limits<std::int64_t>::max() / static_cast<std::int64_t>(SUMMED)) {
			return std::nullopt;
		}
		fields[count++] = *value;
		rest.remove_prefix(stop);
	}
	if (count <= IOWAIT) {
		return std::nullopt;
	}
	MachineTicks ticks;
	for (std::size_t index = 0; index < count; ++index) {
		ticks.total += fields[index];
	}
	ticks.idle = fields[IDLE];
	ticks.iowait = fields[IOWAIT];
	return ticks;
}

std::optional<std::int64_t> parse_sysfs_number(std::string_view text) {
	if (!text.ends_with('\n')) {
		return std::nullopt;
	}
	text = without_blanks(text.substr(0, text.size() - 1));
	if (text.starts_with("0x") || text.starts_with("0X")) {
		return whole_number(text.substr(2), 16);
	}
	return whole_number(text);
}

std::optional<DrmClient> parse_drm_client(std::string_view text) {
	const std::optional<KeyedNumber> id = find_keyed_number(text, "drm-client-id");
	if (!id.has_value() || !id->unit.empty()) {
		return std::nullopt;
	}
	DrmClient client;
	client.id = static_cast<std::uint64_t>(id->number);
	client.pdev = find_keyed_text(text, "drm-pdev").value_or(std::string_view());
	for (const std::string_view key : { std::string_view("drm-memory-vram"), std::string_view("drm-resident-vram") }) {
		if (const std::optional<KeyedNumber> vram = find_keyed_number(text, key)) {
			client.vram_bytes = drm_memory_bytes(*vram);
			break;
		}
	}
	return client;
}

void DrmVramSum::begin(std::string_view pdev) {
	pdev_ = pdev;
	seen_.clear();
	bytes_ = 0;
	any_vram_ = false;
}

void DrmVramSum::add(const DrmClient &client) {
	if (!client.pdev.empty() && client.pdev != pdev_) {
		return;
	}
	if (std::find(seen_.begin(), seen_.end(), client.id) != seen_.end()) {
		return;
	}
	seen_.push_back(client.id);
	if (client.vram_bytes.has_value() && *client.vram_bytes <= std::numeric_limits<std::int64_t>::max() - bytes_) {
		bytes_ += *client.vram_bytes;
		any_vram_ = true;
	}
}

std::optional<std::int64_t> DrmVramSum::total() const {
	return any_vram_ ? std::optional<std::int64_t>(bytes_) : std::nullopt;
}

std::optional<std::uint32_t> pci_vendor_of(std::wstring_view vendor) {
	std::optional<std::uint32_t> found;
	for_each_word<8>(vendor, [&](std::string_view word) {
		for (const auto &[name, id] : PCI_VENDORS) {
			if (!found.has_value() && word == name) {
				found = id;
			}
		}
	});
	return found;
}

std::string_view path_leaf(std::string_view path) {
	while (!path.empty() && path.back() == '/') {
		path.remove_suffix(1);
	}
	const std::size_t slash = path.rfind('/');
	return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

} // namespace gubbins::counters
