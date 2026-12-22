#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <godot_cpp/variant/string.hpp>

namespace gubbins {

/// Asks the engine's analyser what it says of copies of scripts (`advisor::TypeProbe::copy`). It starts the running
/// engine once more, with no window, and that process analyses the copies (`read_types.gd`). So the game's log, its
/// debugger and its frame have none of it. Nothing runs, and no file is written, until `ask` has a new copy.
///
/// The new process compiles what the scripts preload and the scripts of the autoloads that they name, so their
/// `_static_init` can run there. For that reason it asks only while `gubbins/advisor/read_types` is on.
class TypeReader {
public:
	/// A copy of a script, and the path of the script.
	struct Question {
		std::string path;
		std::string copy;

		auto operator<=>(const Question &) const = default;
	};
	/// The errors of a copy's analysis: none where it could not be asked.
	using Answer = std::vector<std::string>;

	TypeReader() = default;
	~TypeReader();
	TypeReader(const TypeReader &) = delete;
	TypeReader &operator=(const TypeReader &) = delete;

	/// Whether the project allows it.
	static bool is_allowed();
	/// Whether the project allows it, and this engine can: an editor build, on a system where it can start a process.
	static bool can_ask();

	/// Asks each question that has no answer yet, unless it is asking already.
	void ask(const std::vector<Question> &questions, std::int64_t now_usec);
	/// Looks for the answers, a few times a second: whether none are awaited any more.
	bool collect(std::int64_t now_usec);
	/// Ends the process, and leaves its questions without an answer.
	void cancel();

	/// The answer to `question`, or null where it was not asked.
	const Answer *answer_to(const Question &question) const;

private:
	void read_answers();
	void clean_up();

	std::map<Question, Answer> answers_;
	std::vector<Question> asked_;
	/// The file of the questions, by its full path.
	godot::String file_;
	std::int32_t process_ = -1;
	std::int64_t started_ = 0;
	std::int64_t looked_ = 0;
};

} // namespace gubbins
