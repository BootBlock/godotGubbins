#include "modules/advisor/logic/engine_api.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace gubbins::advisor {

namespace {

// The names are plain pointers, since tables of this size as views are past what some compilers work out in advance.

constexpr std::uint16_t NO_BASE = 0xFFFF;
/// What stands for a class in `Member::type` where a member gives no object of one (tools/make_engine_api.py).
constexpr std::uint16_t A_VALUE = 0xFFFE;
constexpr std::uint16_t ANYTHING = 0xFFFD;

/// A method or a property whose result is known: an object of the class `type`, or what stands for one; or an array of
/// them.
struct Member {
	const char *name;
	std::uint16_t type;
	bool elements;
};

struct Class {
	const char *name;
	/// The place of the class it extends, or `NO_BASE`.
	std::uint16_t base;
	std::uint16_t first_method;
	std::uint16_t methods;
	std::uint16_t first_member;
	std::uint16_t members;
};

#include "modules/advisor/logic/engine_api_table.inc"

/// The place of `name` in the names that `name_of` reads from `list`, which are in order, or nothing.
template <typename List, typename NameOf>
std::optional<std::size_t> place_of(const List &list, std::string_view name, NameOf name_of) {
	const auto found = std::lower_bound(list.begin(), list.end(), name,
			[&name_of](const auto &item, std::string_view wanted) { return std::string_view(name_of(item)) < wanted; });
	if (found == list.end() || std::string_view(name_of(*found)) != name) {
		return std::nullopt;
	}
	return static_cast<std::size_t>(found - list.begin());
}

std::optional<std::size_t> method_place(std::string_view name) {
	return place_of(METHODS, name, [](const char *method) { return method; });
}

} // namespace

bool is_engine_method(std::string_view name) {
	return method_place(name).has_value();
}

std::span<const char *const> engine_methods() {
	return METHODS;
}

std::optional<EngineClass> engine_class(std::string_view name) {
	const std::optional<std::size_t> place = place_of(CLASSES, name, [](const Class &one) { return one.name; });
	return place.has_value() ? std::optional<EngineClass>(static_cast<EngineClass>(*place)) : std::nullopt;
}

bool engine_class_has(EngineClass of, std::string_view name) {
	const std::optional<std::size_t> method = method_place(name);
	if (!method.has_value()) {
		return false;
	}
	for (std::size_t at = of; at < CLASSES.size(); at = CLASSES[at].base) {
		const auto own = std::span(OWN_METHODS).subspan(CLASSES[at].first_method, CLASSES[at].methods);
		if (std::binary_search(own.begin(), own.end(), static_cast<std::uint16_t>(*method))) {
			return true;
		}
	}
	return false;
}

std::optional<EngineResult> engine_result(EngineClass of, std::string_view name) {
	for (std::size_t at = of; at < CLASSES.size(); at = CLASSES[at].base) {
		const auto own = std::span(MEMBERS).subspan(CLASSES[at].first_member, CLASSES[at].members);
		if (const std::optional<std::size_t> place = place_of(own, name, [](const Member &one) { return one.name; })) {
			const Member &member = own[*place];
			if (member.type == A_VALUE || member.type == ANYTHING) {
				return EngineResult{ member.type == A_VALUE ? EngineGives::VALUE : EngineGives::ANYTHING, 0,
					member.elements };
			}
			return EngineResult{ EngineGives::OBJECT, member.type, member.elements };
		}
	}
	return std::nullopt;
}

static_assert(CLASSES.size() < ANYTHING);

} // namespace gubbins::advisor
