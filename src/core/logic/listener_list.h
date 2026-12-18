#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace gubbins::logic {

/// The listeners one source tells of what it does (a sampler's frame listeners, the cost scopes' sinks): each listed
/// once, told in the order they were added, and safe to change while they are being told. A listener added while they
/// are told is told too, from then on; one removed then is never told again, its place left empty until the telling
/// ends so no other moves. Tellings may nest (a listener's call tells the listeners again); the empty places are swept
/// as the outermost ends. Room is made once (`reserve`), so a telling allocates nothing.
template <typename Listener>
class ListenerList {
public:
	explicit ListenerList(std::size_t room = 0) { listeners_.reserve(room); }

	/// Lists `listener` (never null) unless it is listed already.
	void add(Listener *listener) {
		if (listener != nullptr && std::find(listeners_.begin(), listeners_.end(), listener) == listeners_.end()) {
			listeners_.push_back(listener);
		}
	}

	/// Takes `listener` off the list; it is never told again.
	void remove(Listener *listener) {
		if (listener == nullptr) {
			return;
		}
		const auto found = std::find(listeners_.begin(), listeners_.end(), listener);
		if (found == listeners_.end()) {
			return;
		}
		if (telling_ > 0) {
			*found = nullptr;
			emptied_ = true;
		} else {
			listeners_.erase(found);
		}
	}

	bool empty() const { return listeners_.empty(); }
	/// The listeners listed, those removed during a telling not yet swept included.
	std::size_t size() const { return listeners_.size(); }

	/// Calls `tell(Listener &)` on each listener, by place, so one added meanwhile is told too and a removal moves none.
	template <typename Tell>
	void tell(Tell &&tell) {
		++telling_;
		for (std::size_t index = 0; index < listeners_.size(); ++index) {
			if (Listener *listener = listeners_[index]) {
				tell(*listener);
			}
		}
		if (--telling_ == 0 && emptied_) {
			emptied_ = false;
			std::erase(listeners_, nullptr);
		}
	}

private:
	std::vector<Listener *> listeners_;
	/// How many tellings are under way (they nest).
	std::size_t telling_ = 0;
	/// Whether a listener was removed during a telling, so its empty place waits to be swept.
	bool emptied_ = false;
};

} // namespace gubbins::logic
