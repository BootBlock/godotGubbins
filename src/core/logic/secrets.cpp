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
/// How many of those also name one from further back in the line: `Password for joe: `.
constexpr std::size_t STRONG_STEMS = 3;
/// A word that ends in one of these does: `authtoken`, but not `tokenizer`.
constexpr std::array<std::string_view, 4> SECRET_ENDS{ "token", "tokens", "secret", "secrets" };
constexpr std::array<std::string_view, 6> SECRET_WORDS{ "pwd", "bearer", "passcode", "auth", "authorization", "authorisation" };
/// A name that ends in one of these says something about the secret, and not the secret.
constexpr std::array<std::string_view, 8> PLAIN_ENDS{ "count", "index", "size", "length", "limit", "position", "total", "type" };

struct Pair {
	std::string_view first;
	std::string_view second;
	std::string_view both;
};
/// Two words in a row that name a secret only together.
constexpr std::array<Pair, 14> SECRET_PAIRS{ Pair{ "api", "key", "api_key" }, Pair{ "access", "key", "access_key" },
	Pair{ "private", "key", "private_key" }, Pair{ "auth", "key", "auth_key" }, Pair{ "encryption", "key", "encryption_key" },
	Pair{ "signing", "key", "signing_key" }, Pair{ "session", "key", "session_key" }, Pair{ "license", "key", "license_key" },
	Pair{ "licence", "key", "license_key" }, Pair{ "pass", "code", "passcode" }, Pair{ "ssh", "key", "ssh_key" }, Pair{ "pass", "word", "password" }, Pair{ "pass", "phrase", "passphrase" },
	Pair{ "set", "cookie", "cookie" } };

/// Words between a name and its separator: `Token value: `.
constexpr std::array<std::string_view, 4> FILLERS{ "value", "is", "was", "now" };

constexpr std::string_view HIDDEN_BEGINS = "[hidden: the rest of this entry after the word ";
constexpr std::string_view HIDDEN_ENDS = "]";
/// What stands in the place of a value.
constexpr std::array<std::string_view, 2> MARKS{ "<token>", "<secret>" };
/// What may close a text around a mark.
constexpr std::string_view AFTER_MARK = "\"'`)]}>,.\\ \t\r\n";

constexpr std::string_view KEY_BLOCK_BEGINS = "-----BEGIN ";
constexpr std::string_view KEY_BLOCK_ENDS = "-----END ";
constexpr std::string_view KEY_BLOCK_NAME = "PRIVATE KEY";
constexpr std::string_view DASHES = "-----";

constexpr std::size_t SHORTEST_BEARER = 6;
constexpr std::size_t LONG_BEARER = 16;

/// The words of a name, folded, one after the other. It keeps only the last two.
class NameWords {
public:
	/// The word of the lists that the word ending here is, or makes with the one before it, or empty.
	std::string_view end_word() {
		if (word_.empty()) {
			return {};
		}
		std::string_view found;
		const auto look = [&found](const auto &list, const auto &fits) {
			const auto one = std::find_if(list.begin(), list.end(), fits);
			if (found.empty() && one != list.end()) {
				found = *one;
			}
		};
		look(SECRET_STEMS, [this](std::string_view part) { return word_.find(part) != std::string::npos; });
		look(SECRET_ENDS, [this](std::string_view part) { return word_.ends_with(part); });
		look(SECRET_WORDS, [this](std::string_view part) { return word_ == part; });
		// `api_keys` as well.
		const std::string_view one = std::string_view(word_).substr(0, word_.size() - (word_.ends_with('s') ? 1 : 0));
		const auto pair = std::find_if(SECRET_PAIRS.begin(), SECRET_PAIRS.end(), [this, one](const Pair &two) { // `sessionkey` as well.
			return one.ends_with(two.second) && (one.size() == two.second.size() ? last_ == two.first : one.substr(0, one.size() - two.second.size()).ends_with(two.first)); });
		if (found.empty() && pair != SECRET_PAIRS.end()) {
			found = pair->both;
		}
		last_ = std::move(word_);
		word_.clear();
		return found;
	}
	void add(char letter) { word_ += fold(letter); }
	/// Whether the last word is one of `PLAIN_ENDS`.
	bool ends_plain() const { return std::find(PLAIN_ENDS.begin(), PLAIN_ENDS.end(), last_) != PLAIN_ENDS.end(); }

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

/// What a name says.
struct NameSays {
	/// The word that makes it that of a secret, or empty.
	std::string_view word;
	/// It says something about a secret, as `token_count` does.
	bool is_plain = false;
};

/// Reads `name`. The words before `counts_from` only help to make a pair.
NameSays read_name(std::string_view name, std::size_t counts_from) {
	NameWords words;
	// `PassWORD` and the like: the whole name without regard to capitals.
	NameWords whole;
	std::string_view found;
	const auto end = [&found, counts_from](NameWords &of, std::size_t at) {
		const std::string_view word = of.end_word();
		if (at > counts_from && !word.empty()) {
			found = word;
		}
	};
	for (std::size_t at = 0; at < name.size(); ++at) {
		if (!is_alnum(name[at])) {
			end(words, at);
			end(whole, at);
			continue;
		}
		if (at > 0 && is_alnum(name[at - 1]) && begins_word(name, at)) {
			end(words, at);
		}
		words.add(name[at]);
		whole.add(name[at]);
	}
	end(words, name.size());
	end(whole, name.size());
	return words.ends_plain() && !found.empty() ? NameSays{ {}, true } : NameSays{ found, false };
}

/// `name` with a space in the place of each line break that is written as two characters, or empty where it has none.
std::string without_written_breaks(std::string_view name) {
	std::string text(name);
	bool has_one = false;
	for (std::size_t at = 0; at + 1 < text.size(); ++at) {
		if (text[at] == '\\' && (text[at + 1] == 'n' || text[at + 1] == 'r' || text[at + 1] == 't')) {
			text[at] = text[at + 1] = ' ';
			has_one = true;
		}
	}
	return has_one ? text : std::string();
}

bool is_blank(char c) {
	return c == ' ' || c == '\t' || c == '\r';
}

/// A character that a name before `:` or `=` may have, with the brackets and quotes of `data["password"]` and the
/// backslashes of a quote inside a string.
bool in_name(char c) {
	return !is_space(c) && std::string_view(",;{}=:|/<>").find(c) == std::string_view::npos;
}

/// The place where the name begins that ends at `end`, not before `from`.
std::size_t name_begin(std::string_view text, std::size_t from, std::size_t end) {
	while (end > from && in_name(text[end - 1])) {
		--end;
	}
	return end;
}

/// The place of the bracket that the one before `end` closes, not before `from`, or `end` where none does.
std::size_t bracket_begin(std::string_view text, std::size_t from, std::size_t end) {
	if (end == from || (text[end - 1] != ')' && text[end - 1] != ']')) {
		return end;
	}
	std::size_t depth = 0;
	for (std::size_t at = end; at > from; --at) {
		const char c = text[at - 1];
		depth += c == ')' || c == ']' ? 1 : 0;
		if ((c == '(' || c == '[') && --depth == 0) {
			return at - 1;
		}
	}
	return end;
}

/// The word that says that a secret follows the separator at `end`, or empty. `from` is the place after the separator
/// before it, or the start of the line.
std::string_view word_before(std::string_view text, std::size_t from, std::size_t end) {
	const std::size_t separator = end;
	bool has_brackets = true;
	while (end > from) {
		// The signs of an operator (`!=`, `>=`) and the end of `${API_KEY}` are no name.
		if (is_blank(text[end - 1]) || std::string_view("<>}").find(text[end - 1]) != std::string_view::npos) {
			--end;
			continue;
		}
		// `data["token"]` names one inside its brackets, `tokens[0]` and `Token (dev server)` before them.
		if (const std::size_t bracket = has_brackets ? bracket_begin(text, from, end) : end; bracket < end) {
			if (const std::string_view word = read_name(text.substr(bracket, end - bracket), 0).word; !word.empty()) {
				return word;
			}
			end = bracket;
			continue;
		}
		// Where one has no beginning, none is looked for again, or a line of them would take the square of its length.
		has_brackets = has_brackets && text[end - 1] != ')' && text[end - 1] != ']';
		const std::size_t begin = name_begin(text, from, end);
		const std::string_view name = text.substr(begin, end - begin);
		if (begin == end) {
			break;
		}
		if (std::none_of(name.begin(), name.end(), is_alpha) || std::find(FILLERS.begin(), FILLERS.end(), name) != FILLERS.end()) {
			end = begin;
			continue;
		}
		// The word before a space only makes a pair: `API key: `.
		const std::size_t before = begin > from && text[begin - 1] == ' ' ? name_begin(text, from, begin - 1) : begin;
		const std::string_view both = text.substr(before, end - before);
		const NameSays says = read_name(both, begin - before);
		if (!says.word.empty() || says.is_plain) {
			return says.word;
		}
		if (const std::string broken = without_written_breaks(both); !broken.empty()) {
			if (const std::string_view word = read_name(broken, 0).word; !word.empty()) {
				return word;
			}
		}
		break;
	}
	for (std::size_t stem = 0; stem < STRONG_STEMS; ++stem) {
		for (std::size_t at = from; at + SECRET_STEMS[stem].size() <= separator; ++at) {
			if (folded_at(text, at, SECRET_STEMS[stem])) {
				return SECRET_STEMS[stem];
			}
		}
	}
	return {};
}

/// Whether the colon at `at` stands between a file of code and a line number: `res://ui/token.gd:12`. The name of a file
/// names no value, and a stack has one in each line.
bool is_code_place(std::string_view text, std::size_t at) {
	constexpr std::array<std::string_view, 10> ENDINGS{ ".gd", ".cs", ".tscn", ".tres", ".gdshader", ".cpp", ".cc", ".c", ".h", ".hpp" };
	const std::string_view name = text.substr(0, at);
	std::size_t end = at + 1;
	while (end < text.size() && is_digit(text[end])) {
		++end;
	}
	return text[at] == ':' && end > at + 1 && !is_word_at(text, end) &&
			std::any_of(ENDINGS.begin(), ENDINGS.end(), [name](std::string_view ending) { return name.ends_with(ending); });
}

/// Whether the colon at `at` belongs to the beginning of an address: `res://`.
bool is_address_colon(std::string_view text, std::size_t at) {
	constexpr std::array<std::string_view, 5> SCHEMES{ "res", "user", "uid", "http", "https" };
	const std::string_view name = text.substr(0, at);
	return text.substr(at).starts_with("://") && std::any_of(SCHEMES.begin(), SCHEMES.end(), [name](std::string_view scheme) {
		return name.ends_with(scheme) && !is_word_before(name, name.size() - scheme.size());
	});
}

bool is_known_word(std::string_view word) {
	const auto has = [word](const auto &list) { return std::find(list.begin(), list.end(), word) != list.end(); };
	return has(SECRET_STEMS) || has(SECRET_ENDS) || has(SECRET_WORDS) ||
			std::any_of(SECRET_PAIRS.begin(), SECRET_PAIRS.end(), [word](const Pair &pair) { return pair.both == word; });
}

/// Whether `value`, up to the end of its entry, is only a mark for a value that is gone already, so that a text may pass
/// twice.
bool is_mark(std::string_view value) {
	std::size_t end = 0;
	for (const std::string_view mark : MARKS) {
		end = value.starts_with(mark) ? mark.size() : end;
	}
	if (value.starts_with(HIDDEN_BEGINS)) {
		const std::string_view word = value.substr(HIDDEN_BEGINS.size(), value.find(HIDDEN_ENDS) - HIDDEN_BEGINS.size());
		end = is_known_word(word) ? HIDDEN_BEGINS.size() + word.size() + HIDDEN_ENDS.size() : 0;
	}
	return end > 0 && value.find_first_not_of(AFTER_MARK, end) == std::string_view::npos;
}

void add_named_secret(std::string_view text, std::vector<SecretPart> &found) {
	std::size_t from = 0;
	for (std::size_t at = 0; at < text.size(); ++at) {
		if (text[at] == '\n') {
			from = at + 1;
			continue;
		}
		// A colon that separates nothing leaves the name before it to the next one: `token (a.gd:12): `.
		if ((text[at] != ':' && text[at] != '=') || is_code_place(text, at) || is_address_colon(text, at)) {
			continue;
		}
		const std::string_view word = word_before(text, from, at);
		from = at + 1;
		if (word.empty()) {
			continue;
		}
		const std::size_t value = text.find_first_not_of(" \t\r\n", at + 1);
		if (value != std::string_view::npos && !is_mark(text.substr(value))) {
			found.push_back({ value, text.size(), word });
		}
		return;
	}
}

void add_key_blocks(std::string_view text, std::vector<SecretPart> &found) {
	for (std::size_t at = text.find(KEY_BLOCK_BEGINS); at != std::string_view::npos; at = text.find(KEY_BLOCK_BEGINS, at + 1)) {
		const std::size_t name = at + KEY_BLOCK_BEGINS.size();
		const std::size_t name_end = std::min(text.find(DASHES, name), text.size());
		if (text.substr(name, name_end - name).find(KEY_BLOCK_NAME) == std::string_view::npos) {
			continue;
		}
		const std::size_t last = text.find(KEY_BLOCK_ENDS, name_end);
		const std::size_t dashes = last == std::string_view::npos ? last : text.find(DASHES, last + KEY_BLOCK_ENDS.size());
		const std::size_t end = dashes == std::string_view::npos ? text.size() : dashes + DASHES.size();
		found.push_back({ at, end, {} });
		at = end - 1;
	}
}

/// `user:password@` in an address.
void add_address_secrets(std::string_view text, std::vector<SecretPart> &found) {
	constexpr std::string_view BEGINS = "://";
	for (std::size_t at = text.find(BEGINS); at != std::string_view::npos; at = text.find(BEGINS, at)) {
		at += BEGINS.size();
		const std::size_t end = std::min(text.find_first_of(" \t\r\n\"'`<>", at), text.size());
		const std::string_view address = text.substr(at, end - at);
		// A password may have an @ or a slash of its own, so the last @ is the end.
		const std::size_t last = address.rfind('@');
		if (last != std::string_view::npos && address.substr(0, last).find(':') != std::string_view::npos) {
			found.push_back({ at, at + last, {} });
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
void add_header_keys(std::string_view text, std::vector<SecretPart> &found) {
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
		// Without a blank, `Bearer-Bearer-` would be read again and again.
		if (begin == after) {
			continue;
		}
		std::size_t end = begin;
		while (end < text.size() && in_key(text[end])) {
			++end;
		}
		while (end > begin && text[end - 1] == '.') {
			--end;
		}
		const std::string_view key = text.substr(begin, end - begin);
		if (is_bearer ? is_bearer_key(key) : is_basic_key(key)) {
			found.push_back({ begin, end, {} });
		}
		at = std::max(at, begin - 1);
	}
}

} // namespace

bool is_secret_name(std::string_view name) {
	return !read_name(name, 0).word.empty();
}

std::string hidden_mark(std::string_view word) {
	return word.empty() ? std::string(MARKS[0]) : std::string(HIDDEN_BEGINS) + std::string(word) + std::string(HIDDEN_ENDS);
}

std::vector<SecretPart> find_secrets(std::string_view entry) {
	std::vector<SecretPart> found;
	add_named_secret(entry, found);
	// What follows the name is hidden already.
	const std::string_view rest = entry.substr(0, found.empty() ? entry.size() : found.front().begin);
	add_key_blocks(rest, found);
	add_address_secrets(rest, found);
	add_header_keys(rest, found);
	std::sort(found.begin(), found.end(), [](const SecretPart &left, const SecretPart &right) { return left.begin < right.begin; });
	std::vector<SecretPart> apart;
	for (const SecretPart &part : found) {
		if (!apart.empty() && part.begin <= apart.back().end) {
			apart.back().end = std::max(apart.back().end, part.end);
			apart.back().word = part.word.empty() ? apart.back().word : part.word;
		} else {
			apart.push_back(part);
		}
	}
	return apart;
}

bool has_secret_name(std::string_view property) {
	while (true) {
		const std::size_t end = property.find(':');
		if (is_secret_name(property.substr(0, end))) {
			return true;
		}
		if (end == std::string_view::npos) {
			return false;
		}
		property.remove_prefix(end + 1);
	}
}

} // namespace gubbins::logic
