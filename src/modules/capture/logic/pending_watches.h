#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <vector>

#include "modules/capture/logic/scope_names.h"
#include "modules/capture/logic/scope_totals.h"

namespace gubbins::capture {

/// The watches of names no scope has begun yet, by the key each name is interned by. Asking for a scope's figure never
/// interns its name: the watch waits here until a scope begins under it, and moves to the windows as that frame is
/// drained (`settle`), so the scope's first frame is counted. A name past the intern table's capacity has no id of its
/// own, so its watches wait for ever.
class PendingWatches {
public:
	/// Adds a watch of the name of `key`, of its notes too where `with_notes`. The caller keeps the name alive while it
	/// waits, so that its key stays its own.
	void add(const void *key, bool with_notes) { waiting_.push_back(Watch{ key, with_notes }); }

	/// Takes back one watch added alike; false where none waits.
	bool take(const void *key, bool with_notes) {
		const auto found = std::find(waiting_.begin(), waiting_.end(), Watch{ key, with_notes });
		if (found == waiting_.end()) {
			return false;
		}
		waiting_.erase(found);
		return true;
	}

	/// Moves the watches of every name now interned in `names` to `windows`; nothing to do while no name was added.
	void settle(const ScopeNames &names, ScopeWindows &windows) {
		const std::size_t count = names.count();
		if (waiting_.empty() || count == settled_) {
			return;
		}
		settled_ = count;
		std::erase_if(waiting_, [&](const Watch &watch) {
			const std::optional<ScopeId> id = names.find(watch.key);
			if (!id.has_value() || *id == OVERFLOW_SCOPE) {
				return false;
			}
			windows.watch(*id, watch.with_notes);
			return true;
		});
	}

	std::size_t size() const { return waiting_.size(); }

private:
	struct Watch {
		const void *key = nullptr;
		bool with_notes = false;

		bool operator==(const Watch &other) const = default;
	};

	std::vector<Watch> waiting_;
	/// The names there were as the watches were last settled.
	std::size_t settled_ = 0;
};

} // namespace gubbins::capture
