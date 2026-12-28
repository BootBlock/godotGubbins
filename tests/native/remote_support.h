#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>

#include "modules/remote/platform/system.h"

namespace gubbins::remote {

/// Longer than any answer takes, also on a busy machine. A wait ends as soon as what it waits for comes, so this is never
/// a timing.
inline constexpr std::int64_t HUNG_MS = 20'000;

/// Whether `is_true` becomes true before `HUNG_MS`.
template <typename Condition>
bool comes_true(const Condition &is_true) {
	const auto began = std::chrono::steady_clock::now();
	while (!is_true()) {
		const auto waited = std::chrono::steady_clock::now() - began;
		if (waited > std::chrono::milliseconds(HUNG_MS)) {
			return false;
		}
		// The shortest sleep of Windows is a tick of its clock, 15.6 ms, and most answers come far sooner.
		if (waited < std::chrono::milliseconds(2)) {
			std::this_thread::yield();
		} else {
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	}
	return true;
}

/// A text that no other test and no other process has.
inline std::string test_name() {
	TokenBytes bytes{};
	random_bytes(bytes);
	return token_text(bytes).substr(0, 16);
}

/// A folder of the tests' own inside the private folder.
inline std::string test_folder() {
	return private_subfolder(private_folder(), "tests");
}

} // namespace gubbins::remote
