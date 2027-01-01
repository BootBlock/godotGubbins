#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gubbins::logic {

/// Where a value of the running game lies: a property, a parameter of a shader, a switch of an effect.
template <typename Value>
class ChangePlace {
public:
	virtual ~ChangePlace() = default;
	/// How an answer names it.
	virtual std::string name() const = 0;
	/// The value there now. Nothing where the place is gone.
	virtual std::optional<Value> read() const = 0;
	/// Only for a place that is there.
	virtual void write(const Value &value) = 0;
	/// Whether `read` asks the game. Else it tells what was written last, and nobody sees what the game wrote.
	virtual bool is_readable() const { return true; }
	/// Whether the game still uses what has the place. Else a value there is right and changes nothing that one sees.
	virtual bool is_in_use() const { return true; }
	/// Whether the value there now is `value`, apart from what the game's own sums round.
	virtual bool has(const Value &value) const { return read() == value; }
	/// Why the last `write` did not change the value, for a place that knows it. Else empty.
	virtual std::string problem() const { return {}; }

protected:
	ChangePlace() = default;
	ChangePlace(const ChangePlace &) = default;
	ChangePlace &operator=(const ChangePlace &) = default;
};

/// What became of a change as it was taken back.
enum class ChangeEnd : std::uint8_t {
	BACK, ///< The place has the value of the game again.
	KEPT, ///< The game wrote a value of its own after the change. That one stays.
	REFUSED, ///< The game did not take its own value again: its setter made another one of it.
	UNUSED, ///< The place has the value of the game again, but the game had put it out of use before that.
	UNCHECKED, ///< The place has the value that the undo was given for it, because the game does not tell its own.
	GONE, ///< The place is gone, so there is nothing to put back.
};

/// The values of a running game that somebody else changed for a while, each with the value of the game. It gives and
/// takes back all of them together, and reads each place before it writes the first, because a setter of the game can
/// change more than its own place. A place that has another value than the one it was given was written by the game since
/// then, and the game's value wins.
template <typename Value>
class ChangeJournal {
public:
	struct Change {
		std::unique_ptr<ChangePlace<Value>> place;
		/// What the place must get.
		Value wanted;
		/// What the game had there, from the last `give`.
		std::optional<Value> own{};
		/// What the place had after the last `give`: a setter of the game can round a value or refuse it.
		std::optional<Value> given{};
	};

	void add(std::unique_ptr<ChangePlace<Value>> place, Value wanted) { changes_.push_back({ std::move(place), std::move(wanted) }); }
	const std::vector<Change> &changes() const { return changes_; }
	/// Leaves out each change whose place has the name of one in `other`. Only while the places have the values of the game.
	void leave_out(const ChangeJournal &other) {
		std::erase_if(changes_, [&other](const Change &change) {
			return std::any_of(other.changes_.begin(), other.changes_.end(), [&change](const Change &one) { return one.place->name() == change.place->name(); });
		});
	}
	/// Whether the places have the changed values now.
	bool is_given() const { return is_given_; }

	/// Gives every place its changed value. Nothing where they have it already. Answers the first change whose value a later
	/// one altered. With such changes nobody can tell later what the game wrote, so take them back at once.
	std::optional<std::size_t> give() {
		if (is_given_) {
			return std::nullopt;
		}
		is_given_ = true;
		for (Change &change : changes_) {
			change.own = change.place->read();
		}
		for (Change &change : changes_) {
			change.given.reset();
			if (change.own.has_value()) {
				write_wanted(change);
			}
		}
		for (std::size_t index = 0; index < changes_.size(); ++index) {
			const std::optional<Value> written = std::exchange(changes_[index].given, changes_[index].place->read());
			if (changes_[index].given != written) {
				return index;
			}
		}
		return std::nullopt;
	}

	/// Gives each place its changed value again where the game wrote another one, which is then the value of the game.
	/// For a game that writes a place in every frame.
	void renew() {
		if (!is_given_) {
			return;
		}
		for (Change &change : changes_) {
			if (std::optional<Value> now = change.place->read(); now.has_value() && now != change.given) {
				change.own = std::move(now);
			}
		}
		// Each is read again, because the setter of one can have altered the next.
		for (Change &change : changes_) {
			if (const std::optional<Value> now = change.place->read(); now.has_value() && now != change.given) {
				write_wanted(change);
			}
		}
	}

	/// Puts the value of the game back in every place, and tells what became of each, by change. Empty where nothing is given.
	std::vector<ChangeEnd> take_back() {
		std::vector<ChangeEnd> ends;
		if (!is_given_) {
			return ends;
		}
		is_given_ = false;
		ends.reserve(changes_.size());
		for (const Change &change : changes_) {
			const std::optional<Value> now = change.place->read();
			ends.push_back(!now.has_value() || !change.own.has_value() ? ChangeEnd::GONE
							: now != change.given					   ? ChangeEnd::KEPT
																	   : ChangeEnd::BACK);
		}
		for (std::size_t index = changes_.size(); index-- > 0;) {
			if (ends[index] == ChangeEnd::BACK) {
				changes_[index].place->write(*changes_[index].own);
			}
		}
		for (std::size_t index = 0; index < changes_.size(); ++index) {
			if (ends[index] == ChangeEnd::BACK) {
				ends[index] = end_of(changes_[index]);
			}
		}
		return ends;
	}

private:
	static void write_wanted(Change &change) {
		change.place->write(change.wanted);
		change.given = change.place->read();
	}

	/// What became of `change`, which got its own value back.
	static ChangeEnd end_of(Change &change) {
		ChangePlace<Value> &place = *change.place;
		if (!place.is_readable()) {
			return ChangeEnd::UNCHECKED;
		}
		if (!place.has(*change.own)) {
			// A limit that went back after it can have cut it.
			place.write(*change.own);
		}
		if (!place.read().has_value()) {
			return ChangeEnd::GONE;
		}
		return !place.has(*change.own) ? ChangeEnd::REFUSED : place.is_in_use() ? ChangeEnd::BACK : ChangeEnd::UNUSED;
	}

	std::vector<Change> changes_;
	bool is_given_ = false;
};

} // namespace gubbins::logic
