#pragma once

#include <cstddef>
#include <optional>

namespace gubbins::counters {

/// The one candidate of a walk (the platform's adapters, the kernel's graphics devices) that matches what the engine
/// says of its adapter: none where none matches, and none where more than one does, since the engine's name or vendor
/// cannot tell them apart and a counter of the wrong one would be a guess shown as a figure.
template <typename Id>
class OnlyMatch {
public:
	/// Counts the candidate `id`, which matches; the first is kept.
	void match(Id id) {
		if (matches_++ == 0) {
			first_ = id;
		}
	}

	/// The one candidate that matched, or nothing where none or more than one did.
	std::optional<Id> chosen() const { return matches_ == 1 ? std::optional<Id>(first_) : std::nullopt; }
	/// The candidates that matched.
	std::size_t matches() const { return matches_; }

private:
	Id first_{};
	std::size_t matches_ = 0;
};

} // namespace gubbins::counters
