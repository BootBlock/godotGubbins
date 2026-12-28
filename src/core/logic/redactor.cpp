#include "core/logic/redactor.h"

#include <algorithm>
#include <array>

namespace gubbins::logic {

namespace {

constexpr std::array<std::string_view, REDACTION_KINDS> KIND_NAMES{ "project_path", "user_path", "outside_path",
	"user_name", "host_name", "email", "ip_address", "token" };

constexpr std::string_view OUTSIDE_PROJECT = "<outside project>";
constexpr std::string_view USER_MARK = "<user>";
constexpr std::string_view HOST_MARK = "<host>";
constexpr std::string_view EMAIL_MARK = "<email>";
constexpr std::string_view IP_MARK = "<ip address>";
constexpr std::string_view TOKEN_MARK = "<token>";

/// The names that identify no one, never removed.
constexpr std::array<std::string_view, 11> GENERIC_NAMES{ "root", "admin", "administrator", "user", "users", "guest",
	"runner", "default", "public", "home", "localhost" };
constexpr std::size_t SHORTEST_NAME = 3;

/// The prefixes of well-known keys, as they are written.
constexpr std::array<std::string_view, 16> KEY_PREFIXES{ "github_pat_", "ghp_", "gho_", "ghu_", "ghs_", "ghr_",
	"glpat-", "xoxb-", "xoxp-", "xoxa-", "sk_live_", "sk_test_", "pk_live_", "sk-", "AKIA", "AIza" };

constexpr std::size_t PREFIXED_KEY_LENGTH = 16;
constexpr std::size_t HEX_TOKEN_LENGTH = 32;
constexpr std::size_t MIXED_TOKEN_LENGTH = 24;
constexpr std::size_t UUID_LENGTH = 36;
constexpr std::size_t SHORTEST_TOKEN = PREFIXED_KEY_LENGTH;

bool is_alpha(char c) {
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool is_digit(char c) {
	return c >= '0' && c <= '9';
}

bool is_alnum(char c) {
	return is_alpha(c) || is_digit(c);
}

bool is_hex(char c) {
	return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

/// Part of a word: a letter or digit, or any byte of a character beyond ASCII.
bool is_wordy(char c) {
	return is_alnum(c) || static_cast<unsigned char>(c) >= 0x80;
}

bool is_space(char c) {
	return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

bool is_separator(char c) {
	return c == '/' || c == '\\';
}

char fold(char c) {
	return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

/// Where a path stops.
bool ends_path(char c) {
	return c == '\0' || is_space(c) || std::string_view("\"'`<>|*?").find(c) != std::string_view::npos;
}

/// A character of a path's part.
bool in_segment(char c) {
	return !ends_path(c) && !is_separator(c);
}

/// What may come before a path that starts with a single slash or a tilde: the start, a space, an opening bracket or
/// quote, or a list's punctuation. Never a colon (`res://`, a web link) or a word.
bool opens(char c) {
	return is_space(c) || std::string_view("([{<\"'`=,;|").find(c) != std::string_view::npos;
}

/// The closing punctuation a path never ends in.
bool closes(char c) {
	return std::string_view(".,;:!?)]}").find(c) != std::string_view::npos;
}

bool in_local_part(char c) {
	return is_alnum(c) || std::string_view("._%+-").find(c) != std::string_view::npos;
}

bool in_token(char c) {
	return is_alnum(c) || c == '+' || c == '=' || c == '_' || c == '-';
}

char at_or_nul(std::string_view text, std::size_t at) {
	return at < text.size() ? text[at] : '\0';
}

/// The character before `at`, or a line break at the start.
char before(std::string_view text, std::size_t at) {
	return at == 0 ? '\n' : text[at - 1];
}

/// Whether `text` holds `word` at `at`, without regard to ASCII case (`word` folded).
bool folded_at(std::string_view text, std::size_t at, std::string_view word) {
	if (at + word.size() > text.size()) {
		return false;
	}
	for (std::size_t index = 0; index < word.size(); ++index) {
		if (fold(text[at + index]) != word[index]) {
			return false;
		}
	}
	return true;
}

std::string folded(std::string_view text) {
	std::string out(text);
	std::transform(out.begin(), out.end(), out.begin(), fold);
	return out;
}

/// A drive letter, a colon and a slash of either kind at `at`.
bool drive_at(std::string_view text, std::size_t at) {
	return is_alpha(at_or_nul(text, at)) && at_or_nul(text, at + 1) == ':' && is_separator(at_or_nul(text, at + 2));
}

/// Whether a path starts at `at`, as far as its first characters tell.
bool starts_path(std::string_view text, std::size_t at) {
	const char c = at_or_nul(text, at);
	return is_separator(c) || c == '~' || drive_at(text, at);
}

/// `path` with forward slashes and no run of them, but for a network path's leading two, and no trailing one.
std::string normalised_path(std::string_view path) {
	std::string out;
	out.reserve(path.size());
	for (std::size_t index = 0; index < path.size(); ++index) {
		const char c = path[index] == '\\' ? '/' : path[index];
		if (c == '/' && !out.empty() && out.back() == '/' && !(index == 1 && out.size() == 1)) {
			continue;
		}
		out.push_back(c);
	}
	while (out.size() > 1 && out.back() == '/') {
		out.pop_back();
	}
	return out;
}

/// Whether `path` (normalised) is a Windows path, compared without regard to case: a drive or a network path.
bool any_case_path(std::string_view path) {
	return (path.size() >= 2 && is_alpha(path[0]) && path[1] == ':') || path.starts_with("//");
}

/// Where the path that starts at `start` ends, scanning on from `from`: at a space, a quote, a backtick or one of
/// `<>|*?`, or on past one space into a word that holds a slash and starts no path of its own (a folder with a space
/// in its name), less any closing punctuation at its end (never before `from`).
std::size_t path_end(std::string_view text, std::size_t start, std::size_t from) {
	std::size_t end = from;
	while (true) {
		while (end < text.size() && !ends_path(text[end])) {
			++end;
		}
		if (at_or_nul(text, end) == ' ' && end > start && text[end - 1] != ',' && text[end - 1] != ';') {
			const std::size_t word = end + 1;
			std::size_t word_end = word;
			bool separated = false;
			while (word_end < text.size() && !ends_path(text[word_end])) {
				separated = separated || is_separator(text[word_end]);
				++word_end;
			}
			if (separated && !starts_path(text, word)) {
				end = word_end;
				continue;
			}
		}
		break;
	}
	while (end > from && end > start + 1 && closes(text[end - 1])) {
		--end;
	}
	return end;
}

void add(Redaction &out, RedactionKind kind, std::string_view mark) {
	out.text += mark;
	++out.counts[static_cast<std::size_t>(kind)];
}

std::size_t match_email(std::string_view text, std::size_t at, Redaction &out) {
	if (in_local_part(before(text, at))) {
		return 0;
	}
	std::size_t index = at;
	while (index < text.size() && in_local_part(text[index])) {
		++index;
	}
	if (index == at || at_or_nul(text, index) != '@') {
		return 0;
	}
	std::size_t label = index + 1;
	std::size_t labels = 0;
	std::size_t end = label;
	bool last_alpha = false;
	std::size_t last_length = 0;
	while (true) {
		std::size_t cursor = label;
		bool alpha = true;
		while (cursor < text.size() && (is_alnum(text[cursor]) || text[cursor] == '-')) {
			alpha = alpha && is_alpha(text[cursor]);
			++cursor;
		}
		if (cursor == label) {
			break;
		}
		++labels;
		end = cursor;
		last_alpha = alpha;
		last_length = cursor - label;
		if (at_or_nul(text, cursor) == '.' && is_alnum(at_or_nul(text, cursor + 1))) {
			label = cursor + 1;
			continue;
		}
		break;
	}
	if (labels < 2 || !last_alpha || last_length < 2 || is_wordy(at_or_nul(text, end))) {
		return 0;
	}
	add(out, RedactionKind::EMAIL, EMAIL_MARK);
	return end - at;
}

/// Whether a new word of a name such as `accessToken` begins at `at`.
bool is_capital_in_word(std::string_view text, std::size_t at) {
	const char previous = before(text, at);
	return text[at] >= 'A' && text[at] <= 'Z' && !(previous >= 'A' && previous <= 'Z');
}

/// The place after a quote at `at`, which may be escaped (JSON inside a string of JSON), or `at` where none is.
std::size_t after_quote(std::string_view text, std::size_t at) {
	std::size_t index = at;
	while (at_or_nul(text, index) == '\\') {
		++index;
	}
	const char quote = at_or_nul(text, index);
	return quote == '"' || quote == '\'' || quote == '`' ? index + 1 : at;
}

/// Where the value from `at` ends that `quote` opened, or else its line. In JSON inside a string, the quote itself has
/// backslashes, and an escaped backslash of the value has twice as many as the quote and its own one.
std::size_t quoted_end(std::string_view text, std::size_t at, std::string_view quote) {
	const std::size_t line = std::min(text.find('\n', at), text.size());
	const std::size_t slashes = quote.size() - 1;
	for (std::size_t end = text.find(quote.back(), at); end < line; end = text.find(quote.back(), end + 1)) {
		std::size_t begins = end;
		while (begins > at && text[begins - 1] == '\\') {
			--begins;
		}
		const std::size_t before_quote = end - begins;
		if (before_quote <= slashes) {
			return begins;
		}
		if (before_quote % (2 * quote.size()) == slashes) {
			return end - slashes;
		}
	}
	return line;
}

/// Where the list or the object that begins at `at` ends, or else its line. A bracket inside a string does not count.
std::size_t bracket_end(std::string_view text, std::size_t at) {
	std::size_t depth = 0;
	bool in_string = false;
	for (std::size_t index = at; index < text.size(); ++index) {
		const char c = text[index];
		if (c == '"') {
			in_string = !in_string;
		} else if (!in_string && (c == '[' || c == '{')) {
			++depth;
		} else if (!in_string && (c == ']' || c == '}') && --depth == 0) {
			return index + 1;
		}
	}
	return std::min(text.find('\n', at), text.size());
}

std::size_t match_secret(std::string_view text, std::size_t at, Redaction &out) {
	for (const std::string_view key : SECRET_KEYS) {
		if (!folded_at(text, at, key)) {
			continue;
		}
		const char after = at_or_nul(text, at + key.size());
		if (is_alnum(after) || after == '_' || after == '-') {
			continue;
		}
		std::size_t index = after_quote(text, at + key.size());
		while (at_or_nul(text, index) == ' ' || at_or_nul(text, index) == '\t') {
			++index;
		}
		if (at_or_nul(text, index) != ':' && at_or_nul(text, index) != '=') {
			return 0;
		}
		++index;
		// In ["Password:", 1] the quote after the colon ends the label.
		const std::size_t label_end = after_quote(text, index);
		if (label_end > index && before(text, at) == text[label_end - 1] &&
				after_quote(text, at + key.size()) == at + key.size()) {
			return 0;
		}
		while (at_or_nul(text, index) == ' ' || at_or_nul(text, index) == '\t') {
			++index;
		}
		const std::size_t value = after_quote(text, index);
		if (at_or_nul(text, index) == '[' || at_or_nul(text, index) == '{') {
			index = bracket_end(text, index);
		} else if (value > index) {
			index = quoted_end(text, value, text.substr(index, value - index));
		} else {
			while (index < text.size() && !is_space(text[index]) &&
					std::string_view("\"'`,;<>").find(text[index]) == std::string_view::npos) {
				++index;
			}
		}
		// A text may pass twice, and its marks are no values.
		if (index == value || text.substr(value).starts_with(TOKEN_MARK)) {
			return 0;
		}
		out.text += text.substr(at, value - at);
		add(out, RedactionKind::TOKEN, TOKEN_MARK);
		return index - at;
	}
	return 0;
}

std::size_t match_ipv4(std::string_view text, std::size_t at, Redaction &out) {
	if (before(text, at) == '.') {
		return 0;
	}
	std::size_t index = at;
	for (int part = 0; part < 4; ++part) {
		if (part > 0) {
			if (at_or_nul(text, index) != '.') {
				return 0;
			}
			++index;
		}
		int value = 0;
		std::size_t digits = 0;
		while (digits < 4 && is_digit(at_or_nul(text, index))) {
			value = value * 10 + (text[index] - '0');
			++digits;
			++index;
		}
		if (digits == 0 || digits > 3 || value > 255) {
			return 0;
		}
	}
	const char next = at_or_nul(text, index);
	if (is_wordy(next) || (next == '.' && is_digit(at_or_nul(text, index + 1)))) {
		return 0;
	}
	add(out, RedactionKind::IP_ADDRESS, IP_MARK);
	return index - at;
}

std::size_t match_ipv6(std::string_view text, std::size_t at, Redaction &out) {
	const char previous = before(text, at);
	if (previous == ':' || previous == '.') {
		return 0;
	}
	std::size_t index = at;
	std::size_t groups = 0;
	std::size_t colons = 0;
	bool doubled = false;
	bool letter = false;
	if (at_or_nul(text, index) == ':' && at_or_nul(text, index + 1) == ':') {
		doubled = true;
		colons = 2;
		index += 2;
	}
	while (true) {
		std::size_t cursor = index;
		while (is_hex(at_or_nul(text, cursor))) {
			letter = letter || is_alpha(text[cursor]);
			++cursor;
		}
		if (cursor == index) {
			break;
		}
		if (cursor - index > 4) {
			return 0;
		}
		++groups;
		index = cursor;
		if (at_or_nul(text, index) != ':') {
			break;
		}
		if (at_or_nul(text, index + 1) == ':') {
			if (doubled) {
				break;
			}
			doubled = true;
			colons += 2;
			index += 2;
			continue;
		}
		if (!is_hex(at_or_nul(text, index + 1))) {
			break;
		}
		++colons;
		++index;
	}
	const bool address = colons >= 2 && ((doubled && groups >= 1) || groups >= 6 || (groups >= 3 && letter));
	if (!address || is_wordy(at_or_nul(text, index)) || at_or_nul(text, index) == '_') {
		return 0;
	}
	// An IPv4 address written into its last group (`::ffff:192.0.2.1`) goes with it.
	if (at_or_nul(text, index) == '.' && is_digit(at_or_nul(text, index + 1))) {
		while (is_digit(at_or_nul(text, index)) || at_or_nul(text, index) == '.') {
			++index;
		}
	}
	add(out, RedactionKind::IP_ADDRESS, IP_MARK);
	return index - at;
}

/// The class of a token's character, for counting its changes: 0 a capital, 1 a small letter, 2 a digit, 3 another.
int token_class(char c) {
	if (c >= 'A' && c <= 'Z') {
		return 0;
	}
	if (c >= 'a' && c <= 'z') {
		return 1;
	}
	return is_digit(c) ? 2 : 3;
}

bool is_uuid(std::string_view run) {
	if (run.size() != UUID_LENGTH) {
		return false;
	}
	for (std::size_t index = 0; index < run.size(); ++index) {
		const bool dash = index == 8 || index == 13 || index == 18 || index == 23;
		if (dash ? run[index] != '-' : !is_hex(run[index])) {
			return false;
		}
	}
	return true;
}

bool is_token(std::string_view run) {
	const std::string_view hex = run.starts_with("0x") || run.starts_with("0X") ? run.substr(2) : run;
	if (hex.size() >= HEX_TOKEN_LENGTH && std::all_of(hex.begin(), hex.end(), is_hex)) {
		return true;
	}
	if (is_uuid(run)) {
		return true;
	}
	for (const std::string_view prefix : KEY_PREFIXES) {
		if (run.starts_with(prefix) && run.size() >= prefix.size() + PREFIXED_KEY_LENGTH) {
			return true;
		}
	}
	if (run.size() < MIXED_TOKEN_LENGTH) {
		return false;
	}
	std::array<std::size_t, 4> counts{};
	std::size_t changes = 0;
	int last = -1;
	for (const char c : run) {
		const int kind = token_class(c);
		++counts[static_cast<std::size_t>(kind)];
		if (kind == 3) {
			continue;
		}
		if (last >= 0 && kind != last) {
			++changes;
		}
		last = kind;
	}
	return counts[0] >= 2 && counts[1] >= 2 && counts[2] >= 2 && changes * 2 >= run.size();
}

std::size_t match_token(std::string_view text, std::size_t at, Redaction &out) {
	if (in_token(before(text, at))) {
		return 0;
	}
	std::size_t end = at;
	while (end < text.size() && in_token(text[end])) {
		++end;
	}
	if (end - at < SHORTEST_TOKEN || !is_token(text.substr(at, end - at))) {
		return 0;
	}
	add(out, RedactionKind::TOKEN, TOKEN_MARK);
	return end - at;
}

} // namespace

std::string_view redaction_kind_name(RedactionKind kind) {
	return KIND_NAMES[static_cast<std::size_t>(kind)];
}

Redactor::Redactor(const RedactionInputs &inputs) {
	add_root(inputs.project_dir, RedactionKind::PROJECT_PATH);
	add_root(inputs.user_dir, RedactionKind::USER_PATH);
	std::stable_sort(roots_.begin(), roots_.end(),
			[](const Root &left, const Root &right) { return left.path.size() > right.path.size(); });
	for (const std::string &name : inputs.user_names) {
		add_name(name, RedactionKind::USER_NAME);
	}
	for (const std::string &name : inputs.host_names) {
		add_name(name, RedactionKind::HOST_NAME);
		add_name(std::string_view(name).substr(0, name.find('.')), RedactionKind::HOST_NAME);
	}
	std::stable_sort(names_.begin(), names_.end(),
			[](const Name &left, const Name &right) { return left.text.size() > right.text.size(); });
}

void Redactor::add_root(std::string_view folder, RedactionKind kind) {
	Root root;
	root.path = normalised_path(folder);
	if (root.path.empty() || root.path == "/") {
		return;
	}
	root.any_case = any_case_path(root.path);
	if (root.any_case) {
		root.path = folded(root.path);
	}
	root.kind = kind;
	roots_.push_back(std::move(root));
}

void Redactor::add_name(std::string_view name, RedactionKind kind) {
	const std::string text = folded(name);
	if (text.size() < SHORTEST_NAME ||
			std::find(GENERIC_NAMES.begin(), GENERIC_NAMES.end(), std::string_view(text)) != GENERIC_NAMES.end() ||
			std::any_of(names_.begin(), names_.end(), [&text](const Name &known) { return known.text == text; })) {
		return;
	}
	names_.push_back(Name{ text, kind });
}

std::size_t Redactor::root_end(std::string_view text, std::size_t at, const Root &root) {
	std::size_t index = at;
	for (std::size_t place = 0; place < root.path.size(); ++place) {
		const char wanted = root.path[place];
		if (wanted == '/') {
			if (!is_separator(at_or_nul(text, index))) {
				return 0;
			}
			++index;
			// A run of slashes is one, but for a network path's leading two.
			if (at_or_nul(root.path, place + 1) != '/') {
				while (is_separator(at_or_nul(text, index))) {
					++index;
				}
			}
			continue;
		}
		const char found = at_or_nul(text, index);
		if ((root.any_case ? fold(found) : found) != wanted) {
			return 0;
		}
		++index;
	}
	const char next = at_or_nul(text, index);
	return is_separator(next) || ends_path(next) || closes(next) ? index : 0;
}

std::size_t Redactor::match_path(std::string_view text, std::size_t at, bool is_cut, Redaction &out) const {
	enum class Start : std::uint8_t {
		NONE,
		DRIVE,
		NETWORK,
		SLASH,
		HOME,
	};
	const char previous = before(text, at);
	const char c = text[at];
	Start start = Start::NONE;
	if (drive_at(text, at)) {
		std::size_t index = at + 2;
		while (is_separator(at_or_nul(text, index))) {
			++index;
		}
		start = in_segment(at_or_nul(text, index)) ? Start::DRIVE : Start::NONE;
	} else if (c == '\\' && at_or_nul(text, at + 1) == '\\' && in_segment(at_or_nul(text, at + 2)) &&
			previous != '\\') {
		start = Start::NETWORK;
	} else if (c == '/' && at_or_nul(text, at + 1) == '/' && in_segment(at_or_nul(text, at + 2)) && opens(previous)) {
		start = Start::NETWORK;
	} else if (c == '/' && in_segment(at_or_nul(text, at + 1)) && opens(previous)) {
		start = Start::SLASH;
	} else if (c == '~' && at_or_nul(text, at + 1) == '/' && in_segment(at_or_nul(text, at + 2)) && opens(previous)) {
		start = Start::HOME;
	}
	if (start == Start::NONE) {
		return 0;
	}

	const bool any_case = start == Start::DRIVE || start == Start::NETWORK;
	for (const Root &root : roots_) {
		if (root.any_case != any_case) {
			continue;
		}
		const std::size_t matched = root_end(text, at, root);
		if (matched == 0) {
			continue;
		}
		const std::size_t end = is_separator(at_or_nul(text, matched)) ? path_end(text, at, matched) : matched;
		std::string_view rest = text.substr(matched, end - matched);
		while (!rest.empty() && is_separator(rest.front())) {
			rest.remove_prefix(1);
		}
		out.text += root.kind == RedactionKind::PROJECT_PATH ? "res://" : "user://";
		out.text += normalised_path(rest);
		++out.counts[static_cast<std::size_t>(root.kind)];
		return end - at;
	}

	const std::size_t end = path_end(text, at, at);
	const std::string path = normalised_path(text.substr(at, end - at));
	if (start == Start::SLASH) {
		const std::size_t second = path.find('/', 1);
		if (second == std::string::npos || second + 1 >= path.size()) {
			return 0;
		}
		// Godot's node paths start with /root, and a node's name never holds a dot: the root user's home does.
		if (path.starts_with("/root/")) {
			const std::string_view node_part = std::string_view(path).substr(0, path.find(':'));
			// The dot of a path that goes on after the cut may be there.
			const std::string_view after = text.substr(end);
			const bool may_go_on = is_cut && std::all_of(after.begin(), after.end(), [](char one) { return closes(one) || is_space(one); });
			if (node_part.find('.') == std::string_view::npos && !may_go_on) {
				return 0;
			}
		}
	}
	add(out, RedactionKind::OUTSIDE_PATH, OUTSIDE_PROJECT);
	return end - at;
}

std::size_t Redactor::match_name(std::string_view text, std::size_t at, Redaction &out) const {
	for (const Name &name : names_) {
		if (folded_at(text, at, name.text) && !is_wordy(at_or_nul(text, at + name.text.size()))) {
			add(out, name.kind, name.kind == RedactionKind::USER_NAME ? USER_MARK : HOST_MARK);
			return name.text.size();
		}
	}
	return 0;
}

Redaction Redactor::redact(std::string_view text, std::size_t unsure_bytes) const {
	Redaction out;
	const bool is_cut = unsure_bytes > 0;
	std::size_t sure = text.size() - std::min(text.size(), unsure_bytes);
	// Never inside a character of several bytes.
	while (is_cut && sure > 0 && sure < text.size() && (static_cast<unsigned char>(text[sure]) & 0xC0) == 0x80) {
		--sure;
	}
	out.text.reserve(sure);
	std::size_t at = 0;
	while (at < sure) {
		// Every rule starts where a word does, so a place inside a word is copied at once.
		std::size_t used = 0;
		if (!is_wordy(before(text, at))) {
			used = match_path(text, at, is_cut, out);
			if (used == 0) {
				used = match_email(text, at, out);
			}
			if (used == 0) {
				used = match_secret(text, at, out);
			}
			if (used == 0) {
				used = match_ipv6(text, at, out);
			}
			if (used == 0) {
				used = match_ipv4(text, at, out);
			}
			if (used == 0) {
				used = match_token(text, at, out);
			}
			if (used == 0) {
				used = match_name(text, at, out);
			}
		} else if (is_capital_in_word(text, at)) {
			// The second word of `accessToken`.
			used = match_secret(text, at, out);
		}
		if (used == 0) {
			out.text.push_back(text[at]);
			used = 1;
		}
		at += used;
	}
	return out;
}

} // namespace gubbins::logic
