#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace gubbins {

/// Whether a link for a coding agent is open in this game, for what must show it. The module `remote` sets it before the
/// first scene, and closes the link only as the library unloads. The main thread's.
class AgentLink {
public:
	static bool is_open() { return is_open_; }
	static void set_open(bool is_open) { is_open_ = is_open; }

	/// What agents let this game measure.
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
	/// Null while no link is open.
	static Holder *holder() { return holder_; }
	static void set_holder(Holder *holder) { holder_ = holder; }

private:
	static inline bool is_open_ = false;
	static inline Holder *holder_ = nullptr;
};

} // namespace gubbins
