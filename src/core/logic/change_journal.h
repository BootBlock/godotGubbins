#pragma once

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

protected:
	ChangePlace() = default;
	ChangePlace(const ChangePlace &) = default;
	ChangePlace &operator=(const ChangePlace &) = default;
};

/// What became of a change as it was taken back.
enum class ChangeEnd : std::uint8_t {
	BACK, ///< The place has the value of the game again.
	KEPT, ///< The game wrote a value of its own after the change. That one stays.
	UNCHECKED, ///< The place has the value that the undo was given for it, because the game does not tell its own.
	GONE, ///< The place is gone, so there is nothing to put back.
};

/// The values of a running game that somebody else changed for a while, each with the value of the game. It gives and
/// takes back all of them together: what was changed last goes back first, because two changes can touch one place. A
/// place that has another value than the one it was given was written by the game since then, and the game's value wins.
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
	struct Taken {
		std::size_t change = 0;
		ChangeEnd end = ChangeEnd::BACK;
	};

	void add(std::unique_ptr<ChangePlace<Value>> place, Value wanted) { changes_.push_back({ std::move(place), std::move(wanted) }); }
	const std::vector<Change> &changes() const { return changes_; }
	/// Whether the places have the changed values now.
	bool is_given() const { return is_given_; }

	/// Gives every place its changed value. Nothing where they have it already.
	void give() {
		if (is_given_) {
			return;
		}
		is_given_ = true;
		for (Change &change : changes_) {
			change.own = change.place->read();
			if (!change.own.has_value()) {
				change.given.reset();
				continue;
			}
			change.place->write(change.wanted);
			change.given = change.place->read();
		}
	}

	/// Gives each place its changed value again where the game wrote another one, which is then the value of the game.
	/// For a game that writes a place in every frame.
	void renew() {
		if (!is_given_) {
			return;
		}
		for (Change &change : changes_) {
			const std::optional<Value> now = change.place->read();
			if (!now.has_value() || now == change.given) {
				continue;
			}
			change.own = now;
			change.place->write(change.wanted);
			change.given = change.place->read();
		}
	}

	/// Puts the value of the game back in every place, and tells what became of each. Empty where nothing is given.
	std::vector<Taken> take_back() {
		std::vector<Taken> taken;
		if (!is_given_) {
			return taken;
		}
		is_given_ = false;
		taken.reserve(changes_.size());
		for (std::size_t index = changes_.size(); index-- > 0;) {
			taken.push_back({ index, take_back(changes_[index]) });
		}
		return taken;
	}

private:
	static ChangeEnd take_back(Change &change) {
		const std::optional<Value> now = change.place->read();
		if (!now.has_value() || !change.own.has_value()) {
			return ChangeEnd::GONE;
		}
		if (!(now == change.given)) {
			return ChangeEnd::KEPT;
		}
		change.place->write(*change.own);
		return change.place->is_readable() ? ChangeEnd::BACK : ChangeEnd::UNCHECKED;
	}

	std::vector<Change> changes_;
	bool is_given_ = false;
};

} // namespace gubbins::logic
