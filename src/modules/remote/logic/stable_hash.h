#pragma once

#include <cstdint>

namespace gubbins::remote {

/// FNV-1a. The two programs of the link may come from two compilers, whose `std::hash` can differ.
inline constexpr std::uint64_t HASH_BASIS = 14'695'981'039'346'656'037U;

/// The hash of a text and one more `letter` from the `hash` of the text.
constexpr std::uint64_t hash_with(std::uint64_t hash, char letter) {
	return (hash ^ static_cast<unsigned char>(letter)) * 1'099'511'628'211U;
}

} // namespace gubbins::remote
