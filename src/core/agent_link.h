#pragma once

namespace gubbins {

/// Whether a link for a coding agent is open in this game, for what must show it. The module `remote` sets it before the
/// first scene, and closes the link only as the library unloads. The main thread's.
class AgentLink {
public:
	static bool is_open() { return is_open_; }
	static void set_open(bool is_open) { is_open_ = is_open; }

private:
	static inline bool is_open_ = false;
};

} // namespace gubbins
