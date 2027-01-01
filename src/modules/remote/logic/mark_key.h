#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace gubbins::remote {

/// The key, or the button of a gamepad, with which the person marks a moment.
struct MarkKey {
	/// As the engine writes it: "F11", "Ctrl+Shift+F9". A button of a gamepad is "pad Back".
	std::string name;
	bool is_pad = false;
	/// The engine's code of the key or the number of the button.
	std::int64_t code = 0;
	/// The engine's bits of the keys that are held with it.
	std::int64_t held = 0;
	/// The engine's codes of those keys, in any places. 0 for none.
	std::array<std::int64_t, 4> held_codes{};

	/// Whether a press marks: with exactly the held keys, so Ctrl+F9 is not F9.
	bool is_pressed(bool on_pad, std::int64_t pressed, std::int64_t held_then) const { return is_pad == on_pad && code == pressed && held == held_then; }
	bool operator==(const MarkKey &other) const { return is_pressed(other.is_pad, other.code, other.held); }
};

/// A key or a button that something in the game already waits for.
struct BoundInput {
	/// Who waits for it: "the action jump".
	std::string owner;
	bool is_pad = false;
	/// The codes that it names: of the key, of its place and of its label. 0 for none.
	std::array<std::int64_t, 4> codes{};
	std::int64_t held = 0;

	/// Whether a press of `key` reaches it. The engine asks only for the held keys of the action, so one on F9 alone hears
	/// Ctrl+F9 too. And one on Ctrl hears Ctrl+F9, because the person presses Ctrl first.
	bool hears(const MarkKey &key) const;
};

/// A key that is free, or the reason why there is none.
struct MarkChoice {
	std::optional<MarkKey> key;
	std::string problem;
};

/// Takes `given`, the key that the agent wants, or for none `of_project`, or else the first free one of `usual`. One that is
/// given is never replaced.
MarkChoice choose_mark_key(const std::optional<MarkKey> &given, const std::optional<MarkKey> &of_project, std::span<const MarkKey> usual, std::span<const BoundInput> bound);

} // namespace gubbins::remote
