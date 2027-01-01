#include "modules/remote/logic/mark_key.h"

#include <algorithm>

namespace gubbins::remote {

namespace {

/// The first that hears `key`, or null for a free one.
const BoundInput *owner_of(const MarkKey &key, std::span<const BoundInput> bound) {
	const auto found = std::find_if(bound.begin(), bound.end(), [&key](const BoundInput &one) { return one.hears(key); });
	return found == bound.end() ? nullptr : &*found;
}

} // namespace

bool BoundInput::hears(const MarkKey &key) const {
	return is_pad == key.is_pad && (held & ~key.held) == 0 && std::any_of(codes.begin(), codes.end(), [this, &key](std::int64_t code) {
		return is_pad ? code == key.code : code != 0 && (code == key.code || std::ranges::find(key.held_codes, code) != key.held_codes.end());
	});
}

MarkChoice choose_mark_key(const std::optional<MarkKey> &given, const std::optional<MarkKey> &of_project, std::span<const MarkKey> usual, std::span<const BoundInput> bound) {
	if (given.has_value()) {
		const BoundInput *owner = owner_of(*given, bound);
		if (owner == nullptr) {
			return { given, {} };
		}
		std::string free;
		for (const MarkKey &key : usual) {
			free += owner_of(key, bound) == nullptr ? (free.empty() ? "" : ", ") + key.name : "";
		}
		return { std::nullopt, given->name + " also reaches " + owner->owner + ". " + (free.empty() ? "Give another `key`." : "Free keys are " + free + ".") };
	}
	std::string taken;
	const auto is_free = [&](const MarkKey &key) {
		const BoundInput *owner = owner_of(key, bound);
		taken += owner == nullptr ? "" : (taken.empty() ? "" : ", ") + key.name + " (" + owner->owner + ")";
		return owner == nullptr;
	};
	if (of_project.has_value() && is_free(*of_project)) {
		return { of_project, {} };
	}
	const auto key = std::find_if(usual.begin(), usual.end(), is_free);
	if (key != usual.end()) {
		return { *key, {} };
	}
	return { std::nullopt, "The game uses each key that this watch would take: " + taken + ". Give a free one as `key`, such as Ctrl+Shift+F9." };
}

} // namespace gubbins::remote
