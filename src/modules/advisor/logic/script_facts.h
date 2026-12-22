#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "modules/advisor/logic/gdscript_reader.h"

namespace gubbins::advisor {

/// The place of what a script does not have.
inline constexpr std::uint32_t NOWHERE = static_cast<std::uint32_t>(-1);

/// Two 32-bit places as one key.
constexpr std::uint64_t pair_key(std::uint32_t high, std::uint32_t low) {
	return (static_cast<std::uint64_t>(high) << 32U) | low;
}

/// A function of a script: its statement, and the number of the class that it is in, 0 for the script's own.
struct FunctionPlace {
	std::uint32_t statement = 0;
	std::uint32_t owner = 0;
};

/// What can end a loop, or a run of its block, before its time. None of it is in a lambda, which leaves only itself.
struct LoopExits {
	/// A `break` of the loop itself.
	bool breaks = false;
	/// A `continue` of the loop itself.
	bool continues = false;
	/// A `return` or an `await` in it, or in a loop in it.
	bool leaves = false;
};

/// What a script does with each name anywhere in it, found in one pass over its tokens before any mark is counted: who
/// writes it, who else may hold it, which code is a lambda's, and what leaves a function or a loop early.
///
/// The names are the authority, not the variables: two variables of one name share their facts. So a fact that rules a
/// proof out may rest on another variable of that name, but no write is missed for what it is made on. What it cannot
/// see is another script, a scene's animation, and a second name of one object.
class ScriptFacts {
public:
	/// Finds the facts of `text`. `ids` holds each token's name number (`NOWHERE` for none), of `names` names; `matches`
	/// each bracket's other one; and `inside` the bracket that each token is in.
	void read(const ScriptText &text, std::span<const std::uint32_t> ids, std::size_t names,
			std::span<const std::uint32_t> matches, std::span<const std::uint32_t> inside,
			std::span<const FunctionPlace> functions);

	/// Whether the token at `at` is in the body or the parameters of a lambda, or may be.
	bool in_lambda(std::uint32_t at) const { return lambda_[at] != 0; }

	/// The statement past the block of the one at `statement`, with the block of what goes on with it past a lambda.
	std::uint32_t whole_end(std::uint32_t statement) const;

	/// How often the name is written, or a part or an element of what it names, where the script's setup is not doing
	/// it. The setup is `_init` and `_ready`, as they write the script's own variables in no lambda, where they do not
	/// wait and nothing else in the script calls them. A declaration is no write.
	std::uint32_t later_writes(std::uint32_t id) const { return names_[id].later_writes; }
	/// Whether something but the setup gives the name another value: `x = value`, `object.x = value`.
	bool is_reassigned_later(std::uint32_t id) const { return names_[id].reassigned_later; }
	/// Whether anything past its declaration gives the name another value.
	bool is_reassigned(std::uint32_t id) const { return reassigned_at_.contains(id); }
	/// Whether one of the tokens from `first` up to `end` does.
	bool is_reassigned_between(std::uint32_t id, std::uint32_t first, std::uint32_t end) const;
	/// Whether the function at `function` writes the name, or a part or an element of it, past its declaration; and
	/// whether it gives it another value.
	bool is_written_in(std::uint32_t function, std::uint32_t id) const {
		return written_in_.contains(pair_key(function, id));
	}
	bool is_reassigned_in(std::uint32_t function, std::uint32_t id) const {
		return reassigned_in_.contains(pair_key(function, id));
	}
	/// Whether the container of that name may have another holder, or may change by a call: each mention of it must be an
	/// index, its size, what a loop runs over, or, in the setup, a call that fills it or a new container given to it.
	bool may_be_shared(std::uint32_t id) const { return names_[id].shared; }
	/// Whether a text of the script is the name, so that it may read or write it (`set("speed", 1)`, `tween_property`).
	bool is_in_text(std::uint32_t id) const { return names_[id].in_text; }
	/// Whether the script writes a property whose name it works out as it runs, so that any may be written.
	bool writes_unknown_names() const { return writes_unknown_names_; }

	/// The first statement of the function that may leave it or wait, or `NOWHERE`.
	std::uint32_t first_exit(std::uint32_t function) const { return first_exit_[function]; }
	/// What ends the loop at `statement` early.
	LoopExits exits_of(std::uint32_t statement) const;
	/// Whether the script names `name` other than as a function it declares: a call of it, or its name in a text.
	bool mentions(std::string_view name) const { return mentioned_.contains(name); }

private:
	struct NameFacts {
		std::uint32_t later_writes = 0;
		bool reassigned_later = false;
		bool shared = false;
		bool in_text = false;
	};
	struct OpenLoop {
		std::uint32_t statement = 0;
		/// The statement past its block.
		std::uint32_t end = 0;
	};
	/// The statement and the function being read.
	struct Place {
		std::uint32_t statement = 0;
		std::uint32_t first = 0;
		std::uint32_t end = 0;
		std::uint32_t function = NOWHERE;
		/// Whether the function is the script's setup.
		bool setup = false;
	};

	const Token &token(std::uint32_t at) const { return text_->tokens[at]; }
	bool is_at(std::uint32_t at, std::uint32_t end, std::string_view text) const {
		return at < end && token(at).is(text);
	}
	bool is_keyword(std::uint32_t at, std::uint32_t end, std::string_view text) const {
		return is_at(at, end, text) && token(at).kind == TokenKind::KEYWORD;
	}
	bool is_before(std::uint32_t at, std::uint32_t back, std::uint32_t first, std::string_view text) const {
		return at >= first + back && token(at - back).is(text);
	}
	/// The place of the first token of the chain `self.x` that the name at `at` ends, `at` itself with no `self.`, or
	/// `NOWHERE` where it is a member of anything else.
	std::uint32_t own_start(std::uint32_t at, std::uint32_t first) const;

	void mark_lambdas();
	void mark_mentions();
	/// Closes the loops whose blocks end by `statement`.
	void close_loops(std::uint32_t statement);
	/// Whether a token from `first` up to `end` waits, in no lambda.
	bool waits(std::uint32_t first, std::uint32_t end) const;
	void read_statement(const Place &place);
	void read_exit(const Place &place, std::uint32_t at);
	/// Notes what the assignment at `op` writes.
	void read_write(const Place &place, std::uint32_t op);
	/// Whether the mention of the name at `at` leaves its container with one holder.
	bool keeps_to_itself(const Place &place, std::uint32_t at) const;
	/// Whether the tokens from `first` up to `end` make a container that nothing else holds.
	bool makes_container(std::uint32_t first, std::uint32_t end) const;
	/// Whether the call at `at` writes a property whose name is not written there.
	bool writes_unknown_name(std::uint32_t at, std::uint32_t end) const;

	const ScriptText *text_ = nullptr;
	std::span<const std::uint32_t> ids_;
	std::span<const std::uint32_t> matches_;
	std::span<const std::uint32_t> inside_;

	std::vector<std::uint8_t> lambda_;
	std::vector<NameFacts> names_;
	std::unordered_set<std::uint64_t> written_in_;
	std::unordered_set<std::uint64_t> reassigned_in_;
	/// The places of the assignments that give each name another value, in order.
	std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> reassigned_at_;
	std::vector<std::uint32_t> first_exit_;
	std::unordered_map<std::uint32_t, LoopExits> exits_;
	/// The loops around the statement being read.
	std::vector<OpenLoop> open_loops_;
	std::unordered_set<std::string_view> mentioned_;
	bool writes_unknown_names_ = false;
};

} // namespace gubbins::advisor
