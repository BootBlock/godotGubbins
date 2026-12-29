#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gubbins::remote {

/// When each input of a call goes down and up, in physics steps. One entry follows the other, or begins together with the
/// one before it. An entry stays down for its steps, and until a process frame ran too: at a low frame rate, a node that
/// asks in `_process` would never see a shorter one.
class InputPlan {
public:
	/// The steps after the last release: in the first one a node sees it, and "just released" is true until the second.
	static constexpr std::int64_t STEPS_AFTER = 2;

	struct Entry {
		std::int64_t steps = 1;
		/// Begins with the entry before it.
		bool with_last = false;
		/// The keys, actions and buttons that it presses. One that went up stays up for a step and a process frame
		/// before it goes down again, or the game would see one long press.
		std::vector<std::string> inputs{};
		/// Only passes the time. Nobody has to see it end, so it takes its steps exactly.
		bool is_wait = false;
	};
	enum class State : std::uint8_t {
		WAITS,
		DOWN,
		UP,
		REFUSED, ///< It could not begin, so nothing after it began either.
		CUT, ///< Something else ended the call while it was down.
	};
	struct Progress {
		State state = State::WAITS;
		/// The physics steps with the input down.
		std::int64_t ran = 0;
	};
	/// The entries, by their numbers, whose input changes at the start of a step. What goes up comes first.
	struct Turn {
		std::vector<std::size_t> up;
		std::vector<std::size_t> down;
	};

	explicit InputPlan(std::vector<Entry> entries);

	/// At the start of a physics step, where `process_frame` counts the process frames that ended.
	Turn begin_step(std::int64_t process_frame);
	/// The entry `index` of the last turn could not go down. Those after it in the turn did not either.
	void refuse(std::size_t index);
	/// Whether the game needs no further step. Asked at the start of a step, before `begin_step`.
	bool is_over(std::int64_t process_frame) const;
	/// Ends the plan now. Answers the entries that are down and must go up.
	std::vector<std::size_t> cut();

	const std::vector<Progress> &progress() const { return progress_; }

private:
	struct Moment {
		std::int64_t step = 0;
		std::int64_t process_frame = 0;
	};
	/// Counts a step of the wait `index`. It is over at the start of its last step, so the next entry begins in the step after.
	void run_wait(std::size_t index);
	bool rests(const Entry &entry, std::int64_t process_frame) const;

	std::vector<Entry> entries_;
	std::vector<Progress> progress_;
	/// When each entry last went down or up.
	std::vector<Moment> changed_;
	std::optional<Moment> last_up_;
	std::size_t next_ = 0;
	std::int64_t step_ = 0;
};

/// A key with the keys held for it: "Ctrl+Shift+S" is S with Ctrl and Shift. Nothing for a text with an empty part.
struct KeyChord {
	bool ctrl = false;
	bool shift = false;
	bool alt = false;
	bool meta = false;
	std::string key;
};
std::optional<KeyChord> read_chord(std::string_view text);

/// At most `most` of `names`, those nearest to `name` first. The case of ASCII letters does not matter.
std::vector<std::string> nearest_names(std::string_view name, std::vector<std::string> names, std::size_t most);

} // namespace gubbins::remote
