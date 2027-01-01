#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace gubbins::remote {

/// What a reload of code can take from the running game for ever, or what it cannot be sure of. The agent accepts each by
/// its name.
enum class ReloadRisk : std::uint8_t { AWAITS, THREADS, LAMBDAS, VARIABLES, UNDO, DEBUGGER, COUNT };
inline constexpr std::array<const char *, static_cast<std::size_t>(ReloadRisk::COUNT)> RISK_NAMES{ "awaits", "threads", "lambdas", "variables", "undo", "debugger" };

/// A file of code that loads again.
struct CodeFile {
	std::string path;
	/// The code that the game has.
	std::string before;
	/// The code that it gets: the same where the file only extends a changed one.
	std::string after;
	bool is_script = false;
};

/// What the texts of a reload say about it, and what the game adds to that.
class ReloadReading {
public:
	/// `keeps_static` says whether this engine keeps the values of static variables.
	ReloadReading(const std::vector<CodeFile> &files, bool keeps_static);

	/// Adds a place of `risk` that only the game knows.
	void add(ReloadRisk risk, std::string place);
	/// Why it cannot happen at all, or empty.
	const std::string &problem() const { return problem_; }
	/// Why the agent must first accept something that is not in `accepted`, or measure nothing where something is lost. Empty
	/// where nothing is in the way.
	std::string refusal(const std::set<std::string> &accepted, bool measures) const;
	/// The line of what changes.
	const std::string &changes_line() const { return changes_line_; }
	/// What the agent must know of it meanwhile and after it, a line each.
	std::vector<std::string> notes() const;

private:
	const std::vector<std::string> &at(ReloadRisk risk) const { return places_[static_cast<std::size_t>(risk)]; }

	std::array<std::vector<std::string>, static_cast<std::size_t>(ReloadRisk::COUNT)> places_;
	std::vector<std::string> lost_functions_;
	bool runs_static_code_ = false;
	std::string problem_;
	std::string changes_line_;
};

/// Why a file of this name is no code that a running game can load again, or empty.
std::string no_code_reason(const std::string &path);

} // namespace gubbins::remote
