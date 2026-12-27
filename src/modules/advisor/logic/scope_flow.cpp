#include "modules/advisor/logic/scope_flow.h"

#include <algorithm>
#include <string_view>

namespace gubbins::advisor {

namespace {

/// How many ways are followed at once. Past them some are left out, so that begins may stay two places and the source is
/// not read: never the other way round.
constexpr std::size_t MOST_WAYS = 64;

/// The way with no scope open.
constexpr std::uint32_t NONE_OPEN = 0;

/// Where the statement at `at` starts: itself, or the statement that it goes on with after a lambda's body.
std::uint32_t start_of(const ScriptText &text, std::uint32_t at) {
	const std::uint32_t indent = text.statements[at].indent;
	while (at > 0 && (text.statements[at].continuation || text.statements[at].indent > indent)) {
		--at;
	}
	return at;
}

} // namespace

void ScopeFlow::add(Ways &to, const Ways &from) {
	for (const std::uint32_t way : from) {
		if (to.size() >= MOST_WAYS) {
			return;
		}
		to.insert(way);
	}
}

std::uint32_t ScopeFlow::root_of(std::uint32_t site) {
	std::uint32_t root = site;
	while (shared_[root - first_site_] != root) {
		root = shared_[root - first_site_];
	}
	while (shared_[site - first_site_] != root) {
		site = std::exchange(shared_[site - first_site_], root);
	}
	return root;
}

void ScopeFlow::run(const Call &call, std::vector<ScopeSite> &sites) {
	if (call.kind == Kind::BEGIN) {
		Ways begun;
		for (const std::uint32_t way : now_) {
			const auto next = static_cast<std::uint32_t>(open_.size());
			const auto key = std::make_pair(call.what, way);
			const auto known = known_.lower_bound({ key, 0 });
			if (known != known_.end() && known->first == key) {
				begun.insert(known->second);
				continue;
			}
			known_.insert({ key, next });
			open_.push_back(Open{ call.what, way });
			begun.insert(next);
		}
		now_ = std::move(begun);
		return;
	}
	Ways ended;
	std::uint32_t shared = NOT_FOUND;
	for (const std::uint32_t way : now_) {
		if (way == NONE_OPEN) {
			ended.insert(way);
			continue;
		}
		const Open open = open_[way];
		ScopeSite &site = sites[open.site];
		if (call.kind == Kind::ELEMENTS) {
			site.notes_elements = true;
			continue;
		}
		site.notes_result = site.notes_result || call.kind == Kind::END_WITH;
		site.lines.last = site.closed ? std::max(site.lines.last, call.line) : call.line;
		site.end = site.closed ? std::max(site.end, call.what) : call.what;
		site.closed = true;
		const std::uint32_t root = root_of(open.site);
		if (shared == NOT_FOUND) {
			shared = root;
		} else {
			shared_[root - first_site_] = shared;
		}
		ended.insert(open.around);
	}
	if (call.kind != Kind::ELEMENTS) {
		now_ = std::move(ended);
	}
}

bool ScopeFlow::close(const ScriptText &text, std::uint32_t at, std::uint32_t end) {
	Frame &frame = frames_.back();
	switch (frame.block) {
		case Block::IF: {
			add(frame.out, now_);
			const Token *head = nullptr;
			if (at < end && text.statements[at].indent == text.statements[frame.statement].indent) {
				const std::uint32_t first = statement_head(text.tokens, text.statements[at]);
				head = first < text.statements[at].end ? &text.tokens[first] : nullptr;
			}
			const bool goes_on = head != nullptr && head->kind == TokenKind::KEYWORD;
			if (goes_on && (head->is("elif") || head->is("else"))) {
				now_ = std::move(frame.entry);
				frame.entry = head->is("elif") ? now_ : Ways{};
				frame.end = std::max(text.statements[at].block_end, at + 1);
				return true;
			}
			// With no `else`, the way past every condition; with one, none is left here.
			add(frame.out, frame.entry);
			now_ = std::move(frame.out);
			break;
		}
		case Block::LOOP:
		case Block::MATCH:
			// A loop may run no turn, and a match may have no arm for the value.
			add(frame.out, now_);
			add(frame.out, frame.entry);
			now_ = std::move(frame.out);
			break;
		case Block::ARM: {
			Frame &match = frames_[frames_.size() - 2];
			add(match.out, now_);
			// What follows the last arm is the match's own end, which no way comes to but by an arm.
			now_.clear();
			break;
		}
		case Block::LAMBDA:
			now_ = std::move(frame.entry);
			break;
	}
	frames_.pop_back();
	return false;
}

void ScopeFlow::leave_loop() {
	for (auto frame = frames_.rbegin(); frame != frames_.rend() && frame->block != Block::LAMBDA; ++frame) {
		if (frame->block == Block::LOOP) {
			add(frame->out, now_);
			break;
		}
	}
	now_.clear();
}

void ScopeFlow::enter(const ScriptText &text, std::uint32_t at) {
	const Statement &statement = text.statements[at];
	const bool own_block = statement.opens_block && !opens_lambda(text.tokens, statement);
	// `if any(func(a):` has its own block after the `):` that ends the lambda.
	const Statement &header = own_block ? text.statements[start_of(text, at)] : statement;
	const std::uint32_t first = statement_head(text.tokens, header);
	const bool has_block = statement.block_end > at + 1;
	const auto is_word = [&](std::string_view word) {
		return first < header.end && !header.continuation && text.tokens[first].kind == TokenKind::KEYWORD &&
				text.tokens[first].is(word);
	};
	if (is_word("return")) {
		now_.clear();
	} else if (is_word("break") || is_word("continue")) {
		leave_loop();
	}
	if (!has_block) {
		return;
	}
	Frame frame;
	frame.statement = at;
	frame.end = statement.block_end;
	frame.entry = now_;
	if (!own_block) {
		frame.block = Block::LAMBDA;
	} else if (is_word("if")) {
		frame.block = Block::IF;
	} else if (is_word("for") || is_word("while")) {
		frame.block = Block::LOOP;
	} else if (is_word("match")) {
		frame.block = Block::MATCH;
	} else if (!frames_.empty() && frames_.back().block == Block::MATCH &&
			statement.parent == frames_.back().statement) {
		frame.block = Block::ARM;
		now_ = frames_.back().entry;
	} else {
		frame.block = Block::LAMBDA;
	}
	if (frame.block == Block::LAMBDA) {
		now_ = Ways{ NONE_OPEN };
	}
	frames_.push_back(std::move(frame));
}

void ScopeFlow::settle(const ScriptText &text, std::uint32_t first, std::uint32_t end, std::uint32_t last_line,
		std::vector<ScopeSite> &sites) {
	const auto begun = std::find_if(calls_.begin(), calls_.end(), [](const Call &call) { return call.kind == Kind::BEGIN; });
	if (begun == calls_.end()) {
		calls_.clear();
		return;
	}
	first_site_ = begun->what;
	shared_.clear();
	for (auto site = first_site_; site < sites.size(); ++site) {
		shared_.push_back(site);
		sites[site].lines.last = last_line;
	}
	open_.assign(1, Open{});
	known_.clear();
	frames_.clear();
	now_ = Ways{ NONE_OPEN };

	auto call = calls_.begin();
	for (std::uint32_t at = first; at < end; ++at) {
		bool goes_on = false;
		while (!goes_on && !frames_.empty() && frames_.back().end <= at) {
			goes_on = close(text, at, end);
		}
		for (; call != calls_.end() && call->statement <= at; ++call) {
			run(*call, sites);
		}
		if (!goes_on) {
			enter(text, at);
		}
	}
	calls_.clear();

	// The scopes that share an end have one: the last.
	std::vector<std::uint32_t> last(shared_.size(), 0);
	for (auto site = first_site_; site < sites.size(); ++site) {
		if (sites[site].closed) {
			std::uint32_t &of = last[root_of(site) - first_site_];
			of = std::max(of, sites[site].end);
		}
	}
	for (auto site = first_site_; site < sites.size(); ++site) {
		if (sites[site].closed) {
			sites[site].end = last[root_of(site) - first_site_];
		}
	}
}

} // namespace gubbins::advisor
