#pragma once

#include <cstdint>
#include <optional>

namespace gubbins::remote {

/// What the program that started this game asks for before its first frame. It happens once the engine is ready and the
/// first scene is made, and before any node is in the tree.
class GameStart {
public:
	struct Wishes {
		/// Hold the game before its first physics step (`TimeControl::hold_first_step`).
		bool is_held = false;
		/// The seed of the engine's global random numbers.
		std::optional<std::int64_t> seed;
	};
	/// Only while the library loads.
	static void prepare(const Wishes &wishes);
	/// As the library ends.
	static void close();

private:
	static void on_startup();

	static Wishes wishes_;
};

} // namespace gubbins::remote
