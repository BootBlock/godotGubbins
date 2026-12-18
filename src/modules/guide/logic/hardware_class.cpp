#include "modules/guide/logic/hardware_class.h"

#include <algorithm>
#include <cctype>
#include <array>
#include <string>
#include <utility>

namespace gubbins::guide {

namespace {

constexpr std::array<int, 7> MEMORY_TIERS_GIB{ 4, 8, 16, 32, 64, 128, 256 };
constexpr int ABOVE_TIERS_GIB = 512;
constexpr double GIB = 1024.0 * 1024.0 * 1024.0;

/// Each vendor's words, folded, and the class they give; the first match wins, so `ati` (AMD's old name) comes after
/// the longer names it might sit inside.
constexpr std::array<std::pair<std::string_view, std::string_view>, 14> VENDOR_WORDS{ {
		{ "nvidia", "NVIDIA" },
		{ "geforce", "NVIDIA" },
		{ "advanced micro devices", "AMD" },
		{ "amd", "AMD" },
		{ "radeon", "AMD" },
		{ "intel", "Intel" },
		{ "apple", "Apple" },
		{ "qualcomm", "Qualcomm" },
		{ "snapdragon", "Qualcomm" },
		{ "imagination", "Imagination" },
		{ "microsoft", "Microsoft" },
		{ "mesa", "Mesa" },
		{ "arm", "ARM" },
		{ "ati", "AMD" },
} };

/// Whether `word` stands in `text` as a word of its own (no letter on either side).
bool has_word(std::string_view text, std::string_view word) {
	for (std::size_t at = text.find(word); at != std::string_view::npos; at = text.find(word, at + 1)) {
		const bool open = at == 0 || !std::isalpha(static_cast<unsigned char>(text[at - 1]));
		const std::size_t end = at + word.size();
		const bool close = end >= text.size() || !std::isalpha(static_cast<unsigned char>(text[end]));
		if (open && close) {
			return true;
		}
	}
	return false;
}

} // namespace

std::optional<int> memory_tier_gib(std::int64_t physical_bytes) {
	if (physical_bytes < 1) {
		return std::nullopt;
	}
	const double gib = static_cast<double>(physical_bytes) / GIB;
	for (const int tier : MEMORY_TIERS_GIB) {
		if (gib <= static_cast<double>(tier)) {
			return tier;
		}
	}
	return ABOVE_TIERS_GIB;
}

std::string_view hardware_vendor(std::string_view name) {
	std::string folded(name);
	std::transform(folded.begin(), folded.end(), folded.begin(),
			[](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
	for (const auto &[word, vendor] : VENDOR_WORDS) {
		if (has_word(folded, word)) {
			return vendor;
		}
	}
	return "other";
}

} // namespace gubbins::guide
