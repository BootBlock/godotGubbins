#include "core/logic/secrets.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <utility>

#include "core/logic/letters.h"

namespace gubbins::logic {

namespace {

/// A word that has one of these in it names a secret.
constexpr std::array<std::string_view, 8> SECRET_STEMS{ "password", "passwd", "passphrase", "credential", "apikey", "privatekey",
	"secretkey", "accesskey" };
/// A word that ends in one of these does: `authtoken`, but not `tokenizer`.
constexpr std::array<std::string_view, 4> SECRET_ENDS{ "token", "tokens", "secret", "secrets" };
constexpr std::array<std::string_view, 6> SECRET_WORDS{ "pwd", "bearer", "passcode", "auth", "authorization", "authorisation" };

using Pair = std::pair<std::string_view, std::string_view>;
/// Two words in a row that name a secret only together.
constexpr std::array<Pair, 12> SECRET_PAIRS{ Pair{ "api", "key" }, Pair{ "access", "key" }, Pair{ "private", "key" },
	Pair{ "auth", "key" }, Pair{ "encryption", "key" }, Pair{ "signing", "key" }, Pair{ "session", "key" },
	Pair{ "license", "key" }, Pair{ "ssh", "key" }, Pair{ "pass", "word" }, Pair{ "pass", "phrase" }, Pair{ "set", "cookie" } };

/// What the redactor and its users write in the place of a value.
constexpr std::array<std::string_view, 2> MARKS{ "<token>", "<secret>" };
constexpr std::string_view AFTER_MARK = "\"'`)]}>,.\\ \t\r";

constexpr std::string_view KEY_BLOCK_BEGINS = "-----BEGIN ";
constexpr std::string_view KEY_BLOCK_ENDS = "-----END ";
constexpr std::string_view KEY_BLOCK_NAME = "PRIVATE KEY";
constexpr std::string_view DASHES = "-----";

constexpr std::size_t SHORTEST_BEARER = 6;
constexpr std::size_t LONG_BEARER = 16;

/// The words of a name, folded, one after the other. It keeps only the last two.
class NameWords {
public:
	/// Whether the name so far, up to the word that ends here, names a secret.
	bool end_word() {
		if (word_.empty()) {
			return false;
		}
		const auto has = [this](std::string_view part) { return word_.find(part) != std::string::npos; };
		const auto ends = [this](std::string_view part) { return word_.ends_with(part); };
		const auto is = [this](std::string_view part) { return word_ == part; };
		// `api_keys` as well.
		const std::string_view one = std::string_view(word_).substr(0, word_.size() - (word_.ends_with('s') ? 1 : 0));
		const auto is_pair = [this, one](const Pair &pair) { return last_ == pair.first && one == pair.second; };
		const bool found = std::any_of(SECRET_STEMS.begin(), SECRET_STEMS.end(), has) || std::any_of(SECRET_ENDS.begin(), SECRET_ENDS.end(), ends) ||
				std::any_of(SECRET_WORDS.begin(), SECRET_WORDS.end(), is) || std::any_of(SECRET_PAIRS.begin(), SECRET_PAIRS.end(), is_pair);
		last_ = std::move(word_);
		word_.clear();
		return found;
	}
	void add(char letter) { word_ += fold(letter); }

private:
	std::string last_;
	std::string word_;
};

/// Whether a new word begins at `at`, a letter or digit after another one: `db|Password`, `DB|Password`, `token|2`.
bool begins_word(std::string_view name, std::size_t at) {
	const char previous = name[at - 1];
	const char letter = name[at];
	if (is_digit(previous) != is_digit(letter)) {
		return true;
	}
	return is_capital(letter) && (!is_capital(previous) || (at + 1 < name.size() && is_small(name[at + 1])));
}

/// Whether the words of `name` from `counts_from` on name a secret. The words before it only help to make a pair.
bool names_secret(std::string_view name, std::size_t counts_from) {
	NameWords words;
	// `PassWORD` and the like: the whole name without regard to capitals.
	NameWords whole;
	bool found = false;
	for (std::size_t at = 0; at < name.size(); ++at) {
		if (!is_alnum(name[at])) {
			const bool counts = at > counts_from;
			found = (words.end_word() && counts) || (whole.end_word() && counts) || found;
			continue;
		}
		if (at > 0 && is_alnum(name[at - 1]) && begins_word(name, at)) {
			found = (words.end_word() && at > counts_from) || found;
		}
		words.add(name[at]);
		whole.add(name[at]);
	}
	const bool last = words.end_word();
	return whole.end_word() || last || found;
}

bool is_blank(char c) {
	return c == ' ' || c == '\t' || c == '\r';
}

/// A character that a name before `:` or `=` may have, with the brackets and quotes of `data["password"]` and the
/// backslashes of a quote inside a string.
bool in_name(char c) {
	return !is_space(c) && std::string_view(",;{}=:|/<>").find(c) == std::string_view::npos;
}

/// Whether the name that ends before `separator` is that of a secret. `line` is where its line begins.
bool follows_secret_name(std::string_view text, std::size_t line, std::size_t separator) {
	std::size_t end = separator;
	std::size_t begin = separator;
	// The signs of an operator (`!=`, `>=`, `+=`) are no name, and neither is a run without a letter.
	while (true) {
		while (end > line && (is_blank(text[end - 1]) || text[end - 1] == '<' || text[end - 1] == '>')) {
			--end;
		}
		begin = end;
		bool has_letter = false;
		while (begin > line && in_name(text[begin - 1])) {
			--begin;
			has_letter = has_letter || is_alpha(text[begin]);
		}
		if (has_letter) {
			break;
		}
		if (begin == end) {
			return false;
		}
		end = begin;
	}
	// The word before a space only makes a pair: `API key: `.
	std::size_t from = begin;
	if (from > line && text[from - 1] == ' ') {
		--from;
		while (from > line && in_name(text[from - 1])) {
			--from;
		}
	}
	return names_secret(text.substr(from, end - from), begin - from);
}

/// Whether the colon at `at` stands between a file of code and a line number: `res://ui/token.gd:12`. The name of a file
/// names no value.
bool is_code_place(std::string_view text, std::size_t at) {
	constexpr std::array<std::string_view, 6> ENDINGS{ ".gd", ".tscn", ".tres", ".gdshader", ".cs", ".cpp" };
	const std::string_view name = text.substr(0, at);
	std::size_t end = at + 1;
	while (end < text.size() && is_digit(text[end])) {
		++end;
	}
	return end > at + 1 && !is_word_at(text, end) &&
			std::any_of(ENDINGS.begin(), ENDINGS.end(), [name](std::string_view ending) { return name.ends_with(ending); });
}

/// What may be open in a text so far. In doubt it is open: a closing bracket counts only where nothing says that it may
/// be inside a string.
class OpenSigns {
public:
	void add(char c) {
		if (c == '\r') {
			return;
		}
		switch (c) {
			case '"':
			case '\'':
			case '`': {
				Quote &quote = quotes_[c == '"' ? 0 : c == '\'' ? 1 : 2];
				quote.is_odd = !quote.is_odd;
				if (slashes_ % 2 == 0) {
					quote.is_bare_odd = !quote.is_bare_odd;
				}
				if (slashes_ > 0) {
					is_unsure_ = true;
				}
				run_ = c == last_ ? run_ + 1 : 1;
				is_unsure_ = is_unsure_ || run_ == 3;
				break;
			}
			case '[':
			case '{':
			case '(':
				++depth_;
				break;
			case ']':
			case '}':
			case ')':
				if (depth_ > 0 && !is_unsure_ && !in_quote()) {
					--depth_;
				}
				break;
			default:
				break;
		}
		slashes_ = c == '\\' ? slashes_ + 1 : 0;
		last_ = c;
	}
	/// Whether a value may go on after the line that ends here.
	bool may_go_on() const { return depth_ > 0 || is_unsure_ || in_quote() || last_ == '\\'; }

private:
	struct Quote {
		bool is_odd = false;
		/// Without those that a backslash escapes.
		bool is_bare_odd = false;
	};
	bool in_quote() const {
		return std::any_of(quotes_.begin(), quotes_.end(), [](const Quote &quote) { return quote.is_odd || quote.is_bare_odd; });
	}

	std::array<Quote, 3> quotes_{};
	std::size_t depth_ = 0;
	std::size_t slashes_ = 0;
	int run_ = 0;
	char last_ = '\0';
	/// An escaped quote or a triple one: nothing after it says for sure where a string is.
	bool is_unsure_ = false;
};

/// Whether `value` is only a mark that stands for a value already, so that a text may pass twice.
bool is_mark(std::string_view value) {
	return std::any_of(MARKS.begin(), MARKS.end(), [value](std::string_view mark) {
		return value.starts_with(mark) && value.find_first_not_of(AFTER_MARK, mark.size()) == std::string_view::npos;
	});
}

void add_named_secrets(std::string_view text, std::vector<TextRange> &found) {
	constexpr std::size_t NONE = std::string_view::npos;
	OpenSigns signs;
	bool goes_on = false;
	for (std::size_t line = 0; line < text.size();) {
		const std::size_t end = std::min(text.find('\n', line), text.size());
		std::size_t value = goes_on ? line : NONE;
		for (std::size_t at = line; at < end; ++at) {
			signs.add(text[at]);
			if (value == NONE && (text[at] == ':' || text[at] == '=') && follows_secret_name(text, line, at) && !is_code_place(text, at)) {
				value = at + 1;
			}
		}
		if (value != NONE) {
			while (value < end && is_blank(text[value])) {
				++value;
			}
			// YAML puts `|` or `>` where the value is on the next lines.
			goes_on = text.substr(value, end - value).find_first_not_of("|>+- \t\r") == std::string_view::npos;
			if (value < end && !is_mark(text.substr(value, end - value))) {
				const bool to_the_end = signs.may_go_on();
				found.push_back({ value, to_the_end ? text.size() : end });
				if (to_the_end) {
					return;
				}
			}
		}
		signs.add('\n');
		line = end + 1;
	}
}

void add_key_blocks(std::string_view text, std::vector<TextRange> &found) {
	for (std::size_t at = text.find(KEY_BLOCK_BEGINS); at != std::string_view::npos; at = text.find(KEY_BLOCK_BEGINS, at + 1)) {
		const std::size_t name = at + KEY_BLOCK_BEGINS.size();
		const std::size_t name_end = std::min(text.find(DASHES, name), text.size());
		if (text.substr(name, name_end - name).find(KEY_BLOCK_NAME) == std::string_view::npos) {
			continue;
		}
		const std::size_t last = text.find(KEY_BLOCK_ENDS, name_end);
		const std::size_t dashes = last == std::string_view::npos ? last : text.find(DASHES, last + KEY_BLOCK_ENDS.size());
		const std::size_t end = dashes == std::string_view::npos ? text.size() : dashes + DASHES.size();
		found.push_back({ at, end });
		at = end - 1;
	}
}

/// `user:password@` in an address.
void add_address_secrets(std::string_view text, std::vector<TextRange> &found) {
	constexpr std::string_view BEGINS = "://";
	for (std::size_t at = text.find(BEGINS); at != std::string_view::npos; at = text.find(BEGINS, at)) {
		at += BEGINS.size();
		const std::size_t end = std::min(text.find_first_of(" \t\r\n\"'`<>", at), text.size());
		const std::string_view address = text.substr(at, end - at);
		// A password may have an @ or a slash of its own, so the last @ is the end.
		const std::size_t last = address.rfind('@');
		if (last != std::string_view::npos && address.substr(0, last).find(':') != std::string_view::npos) {
			found.push_back({ at, at + last });
		}
		at = end;
	}
}

/// Whether `text` is base64 for `user:password`, or its start.
bool is_basic_key(std::string_view text) {
	std::uint32_t bits = 0;
	int count = 0;
	bool has_colon = false;
	for (const char c : text) {
		if (c == '=') {
			break;
		}
		const int value = is_capital(c) ? c - 'A' : is_small(c) ? c - 'a' + 26 : is_digit(c) ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
		if (value < 0) {
			return false;
		}
		bits = (bits << 6) | static_cast<std::uint32_t>(value);
		count += 6;
		if (count >= 8) {
			count -= 8;
			const std::uint32_t byte = (bits >> count) & 0xFF;
			if (byte < 0x20 || byte == 0x7F) {
				return false;
			}
			has_colon = has_colon || byte == ':';
		}
	}
	return has_colon;
}

/// Whether `text` looks like a key after `Bearer`, and not like the next word of a sentence.
bool is_bearer_key(std::string_view text) {
	return text.size() >= LONG_BEARER || (text.size() >= SHORTEST_BEARER && !std::all_of(text.begin(), text.end(), is_small));
}

/// The key after the word `Bearer` or `Basic`.
void add_header_keys(std::string_view text, std::vector<TextRange> &found) {
	constexpr std::string_view BEARER = "bearer";
	constexpr std::string_view BASIC = "basic";
	const auto in_key = [](char c) { return is_alnum(c) || std::string_view("+/=._~-").find(c) != std::string_view::npos; };
	for (std::size_t at = text.find_first_of("bB"); at != std::string_view::npos; at = text.find_first_of("bB", at + 1)) {
		const bool is_bearer = folded_at(text, at, BEARER);
		if ((at > 0 && is_alnum(text[at - 1])) || (!is_bearer && !folded_at(text, at, BASIC))) {
			continue;
		}
		const std::size_t after = at + (is_bearer ? BEARER : BASIC).size();
		std::size_t begin = after;
		while (begin < text.size() && is_blank(text[begin])) {
			++begin;
		}
		std::size_t end = begin;
		while (end < text.size() && in_key(text[end])) {
			++end;
		}
		while (end > begin && text[end - 1] == '.') {
			--end;
		}
		const std::string_view key = text.substr(begin, end - begin);
		if (begin > after && (is_bearer ? is_bearer_key(key) : is_basic_key(key))) {
			found.push_back({ begin, end });
		}
		at = std::max(at, begin - 1);
	}
}

} // namespace

bool is_secret_name(std::string_view name) {
	return names_secret(name, 0);
}

std::vector<TextRange> find_secrets(std::string_view text) {
	std::vector<TextRange> found;
	add_named_secrets(text, found);
	add_key_blocks(text, found);
	add_address_secrets(text, found);
	add_header_keys(text, found);
	std::sort(found.begin(), found.end(), [](const TextRange &left, const TextRange &right) { return left.begin < right.begin; });
	std::vector<TextRange> apart;
	for (const TextRange &range : found) {
		if (!apart.empty() && range.begin <= apart.back().end) {
			apart.back().end = std::max(apart.back().end, range.end);
		} else {
			apart.push_back(range);
		}
	}
	return apart;
}

} // namespace gubbins::logic
