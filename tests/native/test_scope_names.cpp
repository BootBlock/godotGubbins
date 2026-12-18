// Pins ScopeNames, the cost scopes' intern table. The regressions each catches: a name given a second id (its time
// split across two rows), a lookup that misses an interned key or finds one never interned, an id handed out past the
// table's capacity (overwriting another name's totals) rather than the shared overflow id, the overflow reported more
// than once or never, a key begun after the table keeps no more keys sent to the locked intern each time rather than
// answered the overflow id with no lock, and two threads interning one new name at once and getting different ids.
#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <thread>
#include <vector>

#include "modules/capture/logic/scope_names.h"

using gubbins::capture::OVERFLOW_SCOPE;
using gubbins::capture::ScopeId;
using gubbins::capture::ScopeNames;

namespace {

/// Stand-ins for the engine's name data: only their addresses are keys.
std::array<char, 1024> KEYS{};

const void *key(std::size_t index) {
	return &KEYS[index];
}

auto keep_nothing = [](const ScopeNames::Interned &) {};

} // namespace

TEST_CASE("a name is interned once and found again with no lock") {
	ScopeNames names;
	CHECK_FALSE(names.find(key(0)).has_value());
	const ScopeNames::Interned first = names.intern(key(0), keep_nothing);
	CHECK(first.added);
	CHECK(first.id == 0);
	CHECK(first.key_index == 0);
	const ScopeNames::Interned second = names.intern(key(1), keep_nothing);
	CHECK(second.id == 1);
	const ScopeNames::Interned again = names.intern(key(0), keep_nothing);
	CHECK_FALSE(again.added);
	CHECK(again.id == 0);
	REQUIRE(names.find(key(1)).has_value());
	CHECK(*names.find(key(1)) == 1);
	CHECK_FALSE(names.find(key(2)).has_value());
	CHECK(names.count() == 2);
}

TEST_CASE("the keep call sees each new name and key once, before the key can be found") {
	ScopeNames names;
	int kept = 0;
	names.intern(key(5), [&](const ScopeNames::Interned &added) {
		CHECK(added.added);
		CHECK_FALSE(names.find(key(5)).has_value()); // not yet published
		++kept;
	});
	names.intern(key(5), [&](const ScopeNames::Interned &) { ++kept; });
	CHECK(kept == 1);
}

TEST_CASE("names past the capacity share the overflow id, reported once") {
	ScopeNames names;
	for (std::size_t index = 0; index < ScopeNames::MAX_NAMES; ++index) {
		REQUIRE(names.intern(key(index), keep_nothing).id == static_cast<ScopeId>(index));
	}
	CHECK_FALSE(names.overflowed());
	const ScopeNames::Interned past = names.intern(key(ScopeNames::MAX_NAMES), keep_nothing);
	CHECK(past.id == OVERFLOW_SCOPE);
	CHECK_FALSE(past.added);
	CHECK(past.first_overflow);
	CHECK(names.overflowed());
	const ScopeNames::Interned later = names.intern(key(ScopeNames::MAX_NAMES + 1), keep_nothing);
	CHECK(later.id == OVERFLOW_SCOPE);
	CHECK_FALSE(later.first_overflow); // reported once
	CHECK(names.count() == ScopeNames::MAX_NAMES);
	// A name past the capacity is still found with no lock, under the shared id.
	REQUIRE(names.find(key(ScopeNames::MAX_NAMES)).has_value());
	CHECK(*names.find(key(ScopeNames::MAX_NAMES)) == OVERFLOW_SCOPE);
}

TEST_CASE("keys past those kept are not kept, and still answer the overflow id") {
	ScopeNames names;
	for (std::size_t index = 0; index < ScopeNames::MAX_KEYS; ++index) {
		names.intern(key(index), keep_nothing);
	}
	const ScopeNames::Interned unkept = names.intern(key(ScopeNames::MAX_KEYS), keep_nothing);
	CHECK(unkept.key_index == ScopeNames::NO_KEY);
	CHECK(unkept.id == OVERFLOW_SCOPE);
	CHECK_FALSE(names.find(key(ScopeNames::MAX_KEYS)).has_value());
}

TEST_CASE("a lookup finds a kept key, leaves a new one to intern, and answers overflow once no key can be kept") {
	ScopeNames names;
	CHECK_FALSE(names.lookup(key(0)).has_value()); // new, with room: to be interned
	names.intern(key(0), keep_nothing);
	REQUIRE(names.lookup(key(0)).has_value());
	CHECK(*names.lookup(key(0)) == 0);
	for (std::size_t index = 1; index < ScopeNames::MAX_KEYS; ++index) {
		names.intern(key(index), keep_nothing);
	}
	CHECK(*names.lookup(key(1)) == 1);
	CHECK(*names.lookup(key(ScopeNames::MAX_KEYS - 1)) == OVERFLOW_SCOPE); // kept, past the names' capacity
	// Full: a key never seen is answered at once, with no intern (no lock), under the overflow id.
	REQUIRE(names.lookup(key(ScopeNames::MAX_KEYS)).has_value());
	CHECK(*names.lookup(key(ScopeNames::MAX_KEYS)) == OVERFLOW_SCOPE);
	CHECK_FALSE(names.find(key(ScopeNames::MAX_KEYS)).has_value()); // and still not interned
}

TEST_CASE("threads interning the same names at once agree on every id") {
	ScopeNames names;
	constexpr std::size_t THREADS = 4;
	constexpr std::size_t NAMES = 100;
	// Steps prime to the count of names, so each thread visits every name, in its own order.
	constexpr std::array<std::size_t, THREADS> STEPS{ 1, 3, 7, 9 };
	std::array<std::array<ScopeId, NAMES>, THREADS> seen{};
	std::vector<std::thread> threads;
	for (std::size_t thread = 0; thread < THREADS; ++thread) {
		threads.emplace_back([&, thread] {
			for (std::size_t index = 0; index < NAMES; ++index) {
				// Each thread walks the names in its own order, so they race to add each.
				const std::size_t name = (index * STEPS[thread] + thread * 25) % NAMES;
				seen[thread][name] = names.intern(key(name), keep_nothing).id;
			}
		});
	}
	for (std::thread &thread : threads) {
		thread.join();
	}
	CHECK(names.count() == NAMES);
	for (std::size_t name = 0; name < NAMES; ++name) {
		for (std::size_t thread = 1; thread < THREADS; ++thread) {
			CHECK(seen[thread][name] == seen[0][name]);
		}
	}
}
