#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace gubbins {

/// Whether a link for a coding agent is open in this game, for what must show it. The module `remote` sets it before the
/// first scene, and closes the link only as the library unloads. The main thread's.
class AgentLink {
public:
	static bool is_open() { return is_open_; }
	static void set_open(bool is_open) { is_open_ = is_open; }

	/// What agents let this game do: measure something, or run with other values.
	class Holder {
	public:
		virtual ~Holder() = default;
		/// A line for each thing that runs. None while nothing does.
		virtual std::vector<std::string> held_lines() = 0;
		/// How many run, which costs nothing to ask.
		virtual std::size_t held_count() const = 0;
		/// Ends all of them, for the person at the game.
		virtual void end_all() = 0;

	protected:
		Holder() = default;
		Holder(const Holder &) = default;
		Holder &operator=(const Holder &) = default;
	};
	/// None while no link is open.
	static void add_holder(Holder *holder) { holders_.push_back(holder); }
	static void remove_holder(Holder *holder) { std::erase(holders_, holder); }

	/// Of all holders, as each of them says it.
	static std::size_t held_count();
	static std::vector<std::string> held_lines();
	static void end_all();

	/// Whether the game has values that an agent gave it for a while, so what it does now is no measure of it.
	static bool is_changing() { return is_changing_; }
	static void set_changing(bool is_changing) {
		is_changing_ = is_changing;
		++change_steps_;
	}
	/// Goes up as such a time begins and as it ends, for one that looks only now and then and must not miss a short one.
	static std::int64_t change_steps() { return change_steps_; }

private:
	static inline bool is_open_ = false;
	static inline bool is_changing_ = false;
	static inline std::int64_t change_steps_ = 0;
	static inline std::vector<Holder *> holders_;
};

inline std::size_t AgentLink::held_count() {
	std::size_t count = 0;
	for (const Holder *holder : holders_) {
		count += holder->held_count();
	}
	return count;
}

inline std::vector<std::string> AgentLink::held_lines() {
	std::vector<std::string> lines;
	for (Holder *holder : holders_) {
		for (std::string &line : holder->held_lines()) {
			lines.push_back(std::move(line));
		}
	}
	return lines;
}

inline void AgentLink::end_all() {
	for (Holder *holder : holders_) {
		holder->end_all();
	}
}

} // namespace gubbins
