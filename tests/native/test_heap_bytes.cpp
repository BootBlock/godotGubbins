// Pins the count of the bytes the heaps have allocated. The regressions each catches: a small allocation that the count
// misses (as the private bytes do, which move in steps), or one still counted once freed; the heap of the engine's C
// runtime left out; a count that fails while other threads allocate; and, on a system with no such count, a number in
// place of "cannot say".
#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "modules/counters/platform/counters_platform.h"

using gubbins::counters::heap_bytes_now;

namespace {

/// Whether this system gives the count: Windows from build 20348, and nothing else.
bool counts_heaps() {
#ifdef _WIN32
	return GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "HeapSummary") != nullptr;
#else
	return false;
#endif
}

} // namespace

TEST_CASE("a system with no count of the heaps says so" * doctest::skip(counts_heaps())) {
	CHECK(heap_bytes_now() < 0);
}

#ifdef _WIN32

namespace {

constexpr std::size_t BLOCKS = 500;
constexpr std::int64_t BLOCK_BYTES = 64;
constexpr std::int64_t PLANTED_BYTES = static_cast<std::int64_t>(BLOCKS) * BLOCK_BYTES;
/// The most a runtime may add to a block: a debug one keeps a record beside each.
constexpr std::int64_t MOST_ADDED_BYTES = static_cast<std::int64_t>(BLOCKS) * 128;

struct Growth {
	std::int64_t before = 0;
	std::int64_t kept = 0;
	std::int64_t freed = 0;
};

/// What the count says before `BLOCKS` blocks are taken, while they are kept, and once they are freed.
template <typename Take, typename Free>
Growth growth_of(Take take, Free free) {
	std::vector<void *> blocks(BLOCKS);
	Growth growth;
	growth.before = heap_bytes_now();
	std::generate(blocks.begin(), blocks.end(), take);
	growth.kept = heap_bytes_now();
	std::for_each(blocks.begin(), blocks.end(), free);
	growth.freed = heap_bytes_now();
	return growth;
}

void check_growth(const Growth &growth) {
	REQUIRE(growth.before > 0);
	CHECK(growth.kept - growth.before >= PLANTED_BYTES);
	CHECK(growth.kept - growth.before <= PLANTED_BYTES + MOST_ADDED_BYTES);
	CHECK(growth.freed == growth.before);
}

} // namespace

TEST_CASE("the count of the heaps moves by what this library allocates and frees" *
		doctest::skip(!counts_heaps())) {
	check_growth(growth_of([] { return ::operator new(BLOCK_BYTES); }, [](void *block) { ::operator delete(block); }));
}

TEST_CASE("the count of the heaps holds the heap of the engine's C runtime" *
		doctest::skip(!counts_heaps())) {
	const HMODULE runtime = LoadLibraryExW(L"msvcrt.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
	REQUIRE(runtime != nullptr);
	const auto take = reinterpret_cast<void *(__cdecl *)(std::size_t)>(
			reinterpret_cast<void *>(GetProcAddress(runtime, "malloc")));
	const auto free = reinterpret_cast<void(__cdecl *)(void *)>(
			reinterpret_cast<void *>(GetProcAddress(runtime, "free")));
	REQUIRE(take != nullptr);
	REQUIRE(free != nullptr);
	check_growth(growth_of([take] { return take(BLOCK_BYTES); }, free));
	FreeLibrary(runtime);
}

TEST_CASE("the heaps are counted while other threads allocate" *
		doctest::skip(!counts_heaps())) {
	std::atomic<bool> stop{ false };
	std::vector<std::thread> threads;
	for (int index = 0; index < 2; ++index) {
		threads.emplace_back([&stop] {
			while (!stop.load()) {
				const auto block = std::make_unique<std::vector<char>>(300);
				std::this_thread::yield();
			}
		});
	}
	std::int64_t least = heap_bytes_now();
	for (int read = 0; read < 200; ++read) {
		least = std::min(least, heap_bytes_now());
	}
	stop.store(true);
	for (std::thread &thread : threads) {
		thread.join();
	}
	CHECK(least > 0);
}

#endif
