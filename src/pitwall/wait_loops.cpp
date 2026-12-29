#include "pitwall/wait_loops.h"

#include <algorithm>
#include <set>
#include <utility>

#include "core/logic/gdscript_reader.h"
#include "modules/remote/logic/path_text.h"
#include "pitwall/game_finder.h"

namespace gubbins::pitwall {

namespace {

using logic::ScriptText;
using logic::Statement;
using logic::Token;
using logic::TokenKind;

/// More scripts than one that extends another through all of these has a circle.
constexpr int MOST_BASES = 32;

bool is_word(const Token &token, std::string_view word) {
	return token.kind == TokenKind::KEYWORD && token.is(word);
}

/// `path` of a script text, seen from the script `from`.
std::string full_path(const std::string &from, std::string_view path) {
	if (path.find("://") != std::string_view::npos) {
		return std::string(path);
	}
	constexpr std::string_view ROOT = "res://";
	const std::string folder = from.substr(ROOT.size(), from.rfind('/') + 1 - ROOT.size());
	return std::string(ROOT) + remote::text_of(remote::path_of(folder + std::string(path)).lexically_normal());
}

/// The functions of a script itself, whose lines begin without a tab. Faster than a whole reading, which most scripts do not need.
std::set<std::string> function_names(std::string_view source) {
	constexpr std::string_view FUNCTION = "func ";
	std::set<std::string> names;
	while (!source.empty()) {
		std::string_view line = source.substr(0, source.find('\n'));
		source.remove_prefix(std::min(source.size(), line.size() + 1));
		const std::size_t at = line.starts_with(FUNCTION) || line.starts_with("static ") || line.starts_with('@') ? line.find(FUNCTION) : std::string_view::npos;
		if (at == std::string_view::npos) {
			continue;
		}
		line.remove_prefix(at + FUNCTION.size());
		line.remove_prefix(std::min(line.find_first_not_of(' '), line.size()));
		names.emplace(line.substr(0, line.find_first_of("( ")));
	}
	return names;
}

/// The last part of the expression that an `await` waits for: `next` and `Frames` of `Frames.next(tree)`.
struct Awaited {
	std::string_view name;
	std::string_view receiver;
	bool is_call = false;
};

class Reader {
public:
	Reader(const std::string &path, std::string_view source) :
			path_(path), text_(logic::read_gdscript(source)), tokens_(text_.tokens) {}

	ScriptFacts facts() {
		for (const Statement &statement : text_.statements) {
			read_names(statement);
			for (std::uint32_t at = statement.first; at < statement.end; ++at) {
				// A lambda in the line runs at another time than its loop.
				if (is_word(tokens_[at], "func") && !is_function(statement, at)) {
					break;
				}
				if (is_word(tokens_[at], "await")) {
					read_await(statement, at);
				}
			}
		}
		return std::move(facts_);
	}

private:
	/// Where an `await` is.
	struct Place {
		std::string function;
		std::string owner;
		bool is_in_loop = false;
		bool is_in_while = false;
	};

	bool is_function(const Statement &statement, std::uint32_t at) const {
		const std::uint32_t head = logic::statement_head(tokens_, statement);
		return at == head || (at == head + 1 && is_word(tokens_[head], "static"));
	}

	void read_names(const Statement &statement) {
		std::uint32_t at = logic::statement_head(tokens_, statement);
		if (at + 1 >= statement.end) {
			return;
		}
		const bool is_outer = statement.parent == logic::NO_STATEMENT;
		if (is_word(tokens_[at], "class")) {
			facts_.inner_classes.emplace_back(tokens_[at + 1].text);
			return;
		}
		if (is_outer && is_word(tokens_[at], "class_name")) {
			facts_.class_name = tokens_[at + 1].text;
			at += 2;
		}
		if (is_outer && at + 1 < statement.end && is_word(tokens_[at], "extends")) {
			const Token &base = tokens_[at + 1];
			const bool is_inner = at + 2 < statement.end && tokens_[at + 2].is(".");
			facts_.base = is_inner ? std::string(ScriptFacts::UNCLEAR) : base.kind == TokenKind::STRING ? full_path(path_, logic::string_content(base)) : std::string(base.text);
		} else if (is_outer && is_word(tokens_[at], "const")) {
			for (std::uint32_t next = at + 2; next + 2 < statement.end; ++next) {
				if (tokens_[next].is("preload") && tokens_[next + 1].is("(") && tokens_[next + 2].kind == TokenKind::STRING) {
					facts_.preloads.emplace(tokens_[at + 1].text, full_path(path_, logic::string_content(tokens_[next + 2])));
					break;
				}
			}
		}
	}

	void read_await(const Statement &statement, std::uint32_t at) {
		const Awaited awaited = read_awaited(at + 1, statement.end);
		const FrameSignals signal{ !awaited.is_call && awaited.name == "process_frame", !awaited.is_call && awaited.name == "physics_frame" };
		if (!signal.any() && !awaited.is_call) {
			return;
		}
		Place place = place_of(statement);
		const std::uint32_t line = tokens_[at].line;
		if (signal.any()) {
			facts_.waits.push_back({ line, signal, std::move(place.function), std::move(place.owner), place.is_in_loop, place.is_in_while });
		} else if (place.is_in_loop) {
			// `super()` is the function of the same name.
			const bool is_same = awaited.name == "super" && awaited.receiver.empty();
			facts_.calls.push_back({ line, is_same ? std::move(place.function) : std::string(awaited.name), std::string(is_same ? awaited.name : awaited.receiver), std::move(place.owner), place.is_in_while });
		}
	}

	Place place_of(const Statement &statement) const {
		Place place;
		// The condition of a `while` runs again in each turn, and what a `for` goes through is made once.
		if (is_word(tokens_[logic::statement_head(tokens_, statement)], "while")) {
			place.is_in_loop = place.is_in_while = true;
		}
		bool is_inside_function = false;
		for (std::uint32_t parent = statement.parent; parent != logic::NO_STATEMENT; parent = text_.statements[parent].parent) {
			const Statement &outer = text_.statements[parent];
			const Statement &start = start_of(parent);
			std::uint32_t head = logic::statement_head(tokens_, start);
			if (head >= start.end) {
				continue;
			}
			head += is_word(tokens_[head], "static") && head + 1 < start.end ? 1U : 0U;
			if (is_word(tokens_[head], "class") && head + 1 < start.end) {
				place.owner = tokens_[head + 1].text;
				break;
			}
			if (is_inside_function) {
				continue;
			}
			if (logic::opens_lambda(tokens_, outer)) {
				is_inside_function = true;
			} else if (is_word(tokens_[head], "func")) {
				is_inside_function = true;
				place.function = head + 1 < start.end ? tokens_[head + 1].text : std::string_view();
			} else if (is_word(tokens_[head], "while") || is_word(tokens_[head], "for")) {
				place.is_in_loop = true;
				place.is_in_while = place.is_in_while || is_word(tokens_[head], "while");
			}
		}
		return place;
	}

	/// The first part of the statement `index`, where the body of a lambda in it parts it: `while any(func(a):`, whose own `:` comes later.
	const Statement &start_of(std::uint32_t index) const {
		const std::uint32_t parent = text_.statements[index].parent;
		while (index > 0 && (text_.statements[index].continuation || text_.statements[index].parent != parent)) {
			--index;
		}
		return text_.statements[index];
	}

	/// The place after the bracket that closes the one at `at`.
	std::uint32_t after_brackets(std::uint32_t at, std::uint32_t end) const {
		std::uint32_t depth = 0;
		for (; at < end; ++at) {
			if (logic::opens_bracket(tokens_[at])) {
				++depth;
			} else if (logic::closes_bracket(tokens_[at]) && --depth == 0) {
				return at + 1;
			}
		}
		return end;
	}

	Awaited read_awaited(std::uint32_t at, std::uint32_t end) const {
		Awaited awaited;
		// `await (get_tree().process_frame)`: what is in the brackets, where nothing follows them.
		while (at < end && tokens_[at].is("(")) {
			const std::uint32_t after = after_brackets(at, end);
			if (after < end && (tokens_[after].is(".") || tokens_[after].is("["))) {
				awaited.receiver = ScriptFacts::UNCLEAR;
				at = after;
				break;
			}
			++at;
		}
		if (at < end && awaited.receiver.empty()) {
			if (tokens_[at].kind != TokenKind::NAME) {
				awaited.receiver = ScriptFacts::UNCLEAR;
			}
			awaited.name = tokens_[at].text;
			++at;
		}
		while (at < end) {
			if (tokens_[at].is(".") && at + 1 < end) {
				const bool is_first = awaited.receiver.empty() && !awaited.is_call;
				awaited.receiver = !is_first ? ScriptFacts::UNCLEAR : awaited.name == "self" ? std::string_view() : awaited.name;
				awaited.name = tokens_[at + 1].text;
				awaited.is_call = false;
				at += 2;
			} else if (tokens_[at].is("(")) {
				awaited.is_call = true;
				at = after_brackets(at, end);
			} else if (tokens_[at].is("[")) {
				awaited.receiver = ScriptFacts::UNCLEAR;
				awaited.name = {};
				awaited.is_call = false;
				at = after_brackets(at, end);
			} else {
				break;
			}
		}
		return awaited;
	}

	const std::string &path_;
	const ScriptText text_;
	const std::vector<Token> &tokens_;
	ScriptFacts facts_;
};

/// Which functions wait for a frame, and which of them a call means.
class Waiters {
public:
	Waiters(const ScriptList &scripts, const std::map<std::string, std::string> &autoloads, const FrameSignals &signals) :
			scripts_(scripts), autoloads_(autoloads) {
		for (const auto &[path, facts] : scripts) {
			if (!facts->class_name.empty()) {
				classes_.emplace(facts->class_name, path);
			}
			for (const ScriptFacts::Wait &wait : facts->waits) {
				if (!wait.function.empty() && wait.signal.has_one_of(signals)) {
					functions_[wait.function].insert({ path, wait.owner });
				}
			}
		}
	}

	enum class Match : std::uint8_t { NONE, NAME_ONLY, SURE };

	Match match(const std::string &path, const ScriptFacts &facts, const ScriptFacts::Call &call) const {
		const auto found = functions_.find(call.function);
		if (found == functions_.end()) {
			return Match::NONE;
		}
		const std::set<Place> &places = found->second;
		if (call.receiver.empty() && call.owner.empty()) {
			if (const Match own = match_from(path, call.function, places); own != Match::NONE) {
				return own;
			}
			// The function of a script that extends this one can run in its place.
			return std::any_of(places.begin(), places.end(), [&](const Place &place) { return place.second.empty() && extends(place.first, path); }) ? Match::NAME_ONLY : Match::NONE;
		}
		if (call.receiver.empty()) {
			return places.contains({ path, call.owner }) ? Match::SURE : Match::NAME_ONLY;
		}
		if (call.receiver == "super" && call.owner.empty()) {
			const Base base = base_of(path);
			return base.is_unknown ? Match::NAME_ONLY : base.path == nullptr ? Match::NONE : match_from(*base.path, call.function, places);
		}
		if (std::find(facts.inner_classes.begin(), facts.inner_classes.end(), call.receiver) != facts.inner_classes.end()) {
			return places.contains({ path, call.receiver }) ? Match::SURE : Match::NAME_ONLY;
		}
		const std::string *script = script_of(facts, call.receiver);
		return script == nullptr || !scripts_.contains(*script) ? Match::NAME_ONLY : match_from(*script, call.function, places);
	}

private:
	/// A script and an inner class of it, or empty.
	using Place = std::pair<std::string, std::string>;

	/// The script that a script extends. Null for a class of the engine, and `is_unknown` where the project has no such file.
	struct Base {
		const std::string *path = nullptr;
		bool is_unknown = false;
	};
	Base base_of(const std::string &path) const {
		const ScriptFacts &facts = *scripts_.at(path);
		const std::string *base = facts.base.find("://") != std::string::npos ? &facts.base : script_of(facts, facts.base);
		if (base == nullptr) {
			return { nullptr, facts.base == ScriptFacts::UNCLEAR };
		}
		return scripts_.contains(*base) ? Base{ base, false } : Base{ nullptr, true };
	}

	/// Whether the function that runs for `path`, its own or the nearest one that it inherits, is in `places`.
	Match match_from(const std::string &path, const std::string &function, const std::set<Place> &places) const {
		const std::string *script = &path;
		for (int count = 0; count < MOST_BASES; ++count) {
			if (scripts_.at(*script)->functions.contains(function)) {
				return places.contains({ *script, {} }) ? Match::SURE : Match::NONE;
			}
			const Base base = base_of(*script);
			if (base.path == nullptr) {
				return base.is_unknown ? Match::NAME_ONLY : Match::NONE;
			}
			script = base.path;
		}
		return Match::NONE;
	}

	bool extends(const std::string &path, const std::string &wanted) const {
		const std::string *script = &path;
		for (int count = 0; count < MOST_BASES && script != nullptr; ++count) {
			script = base_of(*script).path;
			if (script != nullptr && *script == wanted) {
				return true;
			}
		}
		return false;
	}

	const std::string *script_of(const ScriptFacts &facts, const std::string &name) const {
		for (const std::map<std::string, std::string> *names : { &facts.preloads, &classes_, &autoloads_ }) {
			if (const auto found = names->find(name); found != names->end()) {
				return &found->second;
			}
		}
		return nullptr;
	}

	const ScriptList &scripts_;
	const std::map<std::string, std::string> &autoloads_;
	std::map<std::string, std::string> classes_;
	std::map<std::string, std::set<Place>> functions_;
};

} // namespace

ScriptFacts script_facts(const std::string &path, std::string_view source) {
	std::set<std::string> functions = function_names(source);
	// Most scripts never wait. Of those, only the names at the top count.
	if (source.find("await") == std::string_view::npos) {
		source = source.substr(0, std::min(source.find("\nfunc "), source.find("\nstatic func ")));
	}
	ScriptFacts facts = Reader(path, source).facts();
	facts.functions = std::move(functions);
	return facts;
}

std::vector<WaitLoop> wait_loops(const ScriptList &scripts, const std::map<std::string, std::string> &autoloads, const FrameSignals &signals) {
	const Waiters waiters(scripts, autoloads, signals);
	std::vector<WaitLoop> loops;
	for (const auto &[path, facts] : scripts) {
		const std::size_t first = loops.size();
		for (const ScriptFacts::Wait &wait : facts->waits) {
			if (wait.is_in_loop && wait.signal.has_one_of(signals)) {
				loops.push_back({ path, wait.line, wait.is_in_while, {}, false });
			}
		}
		for (const ScriptFacts::Call &call : facts->calls) {
			if (const Waiters::Match match = waiters.match(path, *facts, call); match != Waiters::Match::NONE) {
				loops.push_back({ path, call.line, call.is_in_while, call.function, match == Waiters::Match::NAME_ONLY });
			}
		}
		std::stable_sort(loops.begin() + static_cast<std::ptrdiff_t>(first), loops.end(), [](const WaitLoop &one, const WaitLoop &other) { return one.line < other.line; });
	}
	return loops;
}

std::map<std::string, std::string> autoload_scripts(std::string_view project) {
	std::map<std::string, std::string> scripts;
	for (const auto &[name, value] : project_texts(project, "autoload")) {
		const std::string path = value.substr(value.starts_with("*") ? 1 : 0);
		if (path.ends_with(".gd")) {
			scripts.emplace(name, path);
		}
	}
	return scripts;
}

} // namespace gubbins::pitwall
