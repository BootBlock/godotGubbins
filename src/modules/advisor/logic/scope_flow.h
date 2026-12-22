#pragma once

#include <cstddef>
#include <cstdint>
#include <set>
#include <utility>
#include <vector>

#include "modules/advisor/logic/gdscript_reader.h"
#include "modules/advisor/logic/static_read.h"

namespace gubbins::advisor {

/// Pairs the begins and the ends of one function's cost scopes, by the ways that its statements can run.
///
/// It follows each branch of an `if` and a `match`, each loop as run once and not at all, and each `return`, `break` and
/// `continue`, and keeps which scopes are open on each way. An end closes the innermost scope of every way that comes to
/// it. So begins that one end can close are ways to begin the same work, and they are one place, however many ends that
/// work has. The code of a lambda is followed on its own, since it runs when something calls it.
///
/// It follows what a condition may give, not what it does give, so it can see a way that never runs.
class ScopeFlow {
public:
	/// The scope at `site` of the script's scopes begins in the statement `statement`. Each call comes in the order in
	/// which the statements run it.
	void begin(std::uint32_t statement, std::uint32_t site) { calls_.push_back({ statement, Kind::BEGIN, site, 0 }); }
	/// The end whose method is the token `method`, on `line`, with a result where `gives_result`.
	void end(std::uint32_t statement, std::uint32_t method, std::uint32_t line, bool gives_result) {
		calls_.push_back({ statement, gives_result ? Kind::END_WITH : Kind::END, method, line });
	}
	/// The innermost open scope is given its elements.
	void elements(std::uint32_t statement) { calls_.push_back({ statement, Kind::ELEMENTS, 0, 0 }); }

	/// Gives each scope begun its last line, its end and its notes in `sites`, and forgets the calls. The function's
	/// statements are those of `text` from `first` up to `end`, and its last line is `last_line`.
	void settle(const ScriptText &text, std::uint32_t first, std::uint32_t end, std::uint32_t last_line,
			std::vector<ScopeSite> &sites);

private:
	enum class Kind : std::uint8_t { BEGIN, END, END_WITH, ELEMENTS };
	struct Call {
		std::uint32_t statement = 0;
		Kind kind = Kind::BEGIN;
		/// The scope's place for a begin, the method's token for an end.
		std::uint32_t what = 0;
		std::uint32_t line = 0;
	};

	/// The scopes open on one way: the innermost, and those around it as another of these; 0 for none.
	struct Open {
		std::uint32_t site = 0;
		std::uint32_t around = 0;
	};
	/// The ways that come to one place, each once, by their place in `open_`.
	using Ways = std::set<std::uint32_t>;

	enum class Block : std::uint8_t { IF, LOOP, MATCH, ARM, LAMBDA };
	/// A block that the statement being followed is in.
	struct Frame {
		Block block = Block::IF;
		/// Its statement, and the one past it.
		std::uint32_t statement = 0;
		std::uint32_t end = 0;
		/// The ways that came to it, and those that leave it.
		Ways entry;
		Ways out;
	};

	void run(const Call &call, std::vector<ScopeSite> &sites);
	/// Closes the innermost block before the statement `at`. True where that statement goes on with it (`elif`, `else`).
	bool close(const ScriptText &text, std::uint32_t at, std::uint32_t end);
	/// Opens the block of the statement `at`, or follows a statement that leaves one.
	void enter(const ScriptText &text, std::uint32_t at);
	void leave_loop();
	/// The first of the scopes that share an end with `site`.
	std::uint32_t root_of(std::uint32_t site);
	static void add(Ways &to, const Ways &from);

	std::vector<Call> calls_;
	std::vector<Open> open_;
	/// The place in `open_` of each scope with what is around it.
	std::set<std::pair<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t>> known_;
	std::vector<Frame> frames_;
	Ways now_;
	/// By the scopes that the function begins, from `first_site_`: the scope that each shares an end with.
	std::vector<std::uint32_t> shared_;
	std::uint32_t first_site_ = 0;
};

} // namespace gubbins::advisor
