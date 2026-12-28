#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <string>
#include <string_view>
#include <vector>

namespace gubbins::logic {

/// The names a secret's value follows, folded.
inline constexpr std::array<std::string_view, 17> SECRET_KEYS{ "password", "passwd", "pwd", "secret", "token", "api_key",
	"apikey", "api-key", "access_key", "access_token", "auth_token", "private_key", "client_secret", "secret_key",
	"accesskey", "privatekey", "secretkey" };

/// What the redactor rewrote or removed, one count a kind.
enum class RedactionKind : std::uint8_t {
	PROJECT_PATH, ///< An absolute path inside the project, rewritten to `res://...`.
	USER_PATH, ///< An absolute path inside the user data folder, rewritten to `user://...`.
	OUTSIDE_PATH, ///< Any other absolute path, replaced by `<outside project>`.
	USER_NAME, ///< The operating system's user name, replaced by `<user>`.
	HOST_NAME, ///< The machine's or host's name, replaced by `<host>`.
	EMAIL, ///< An email address, replaced by `<email>`.
	IP_ADDRESS, ///< An IPv4 or IPv6 address, replaced by `<ip address>`.
	TOKEN, ///< A token-like string (a key, a hash, a secret), replaced by `<token>`.
};

/// How many kinds there are.
inline constexpr std::size_t REDACTION_KINDS = 8;

/// The name of `kind` (`project_path`, `user_path`, `outside_path`, `user_name`, `host_name`, `email`, `ip_address`,
/// `token`).
std::string_view redaction_kind_name(RedactionKind kind);

/// The count of each kind, indexed by `RedactionKind`.
using RedactionCounts = std::array<std::size_t, REDACTION_KINDS>;

/// What the redactor is told of the machine it runs on: the project's folder and the user data folder (absolute, with
/// either slash), and the names to remove: the operating system's user names and the machine's and host's names.
struct RedactionInputs {
	std::string project_dir;
	std::string user_dir;
	std::vector<std::string> user_names;
	std::vector<std::string> host_names;
};

/// A text redacted, and what was redacted in it.
struct Redaction {
	std::string text;
	RedactionCounts counts{};

	std::size_t total() const { return std::accumulate(counts.begin(), counts.end(), std::size_t{ 0 }); }
};

/// Takes what is personal out of a finished text (a prompt, an evidence bundle) before anyone sees it, in one pass from
/// the start, each place matched by the first rule that matches there and never looked at again:
///
/// - **Paths.** An absolute path starts with a drive letter, a colon and a slash of either kind; with two backslashes
///   or two slashes (a network path); with a slash after a space or an opening bracket or quote (never after a colon,
///   so `res://` and web links pass); or with a tilde and a slash. It runs to a space, a quote, a backtick, `<`, `>`,
///   `|`, `*` or `?`, and on past a single space when the next word holds a slash of either kind and does not start a
///   path of its own (a folder name with a space in it), less any closing punctuation at its end. One inside the
///   project's folder becomes `res://` and the rest of the path with forward slashes, one inside the user data folder
///   `user://` and the rest, the longer folder winning where one holds the other (each folder is matched as given,
///   spaces and all, before the path's end is judged); any other is `<outside project>`.
///   Drive-letter and network paths compare without regard to case or slash kind. A path that starts with a single
///   slash needs at least two parts, so a lone `/tmp` is left. A path under `/root` is the root user's home only
///   when the part before any colon holds a dot: Godot's node paths start with `/root` and a node's name can never
///   hold a dot, so `/root/Main/Player` is kept as the node path it is.
/// - **Email addresses**: a local part of letters, digits and `._%+-`, an `@` and a domain of two labels or more, the
///   last of two letters or more.
/// - **Secrets by name**: a value (in quotes, all of it to the closing one) after `password`, `passwd`, `pwd`, `secret`, `secret_key`, `token`, `api_key` (or
///   `apikey`, `api-key`), `access_key`, `access_token`, `auth_token`, `private_key` or `client_secret`, then `:` or
///   `=`. The name may be in quotes too, and the value a list or an object, as in JSON. The name may end a longer one
///   (`db_password`, `accessToken`).
/// - **IP addresses**: four numbers of 0 to 255 joined by dots; or groups of one to four hexadecimal digits joined by
///   colons, with a `::`, six groups or more, or three or more with a letter among them (so a time, `12:30:45`, is
///   left).
/// - **Tokens**: a run of letters, digits and `+=_-` (a slash and a dot end one) that is 32 hexadecimal digits or more
///   (after an optional `0x`); a UUID; one of 16 characters or more after a well-known key prefix (`ghp_`, `gho_`,
///   `ghu_`, `ghs_`, `ghr_`, `github_pat_`, `glpat-`, `xoxb-`, `xoxp-`, `xoxa-`, `sk-`, `sk_live_`, `sk_test_`,
///   `pk_live_`, `AKIA`, `AIza`); or one of 24 characters or more with at least two digits, two capitals and two small
///   letters, that changes between capitals, small letters and digits at least once every two characters (random
///   text does; a long CamelCase name with a number in it does not).
/// - **Names**: each user and host name given, without regard to ASCII case, where neither side touches a letter or
///   digit (an underscore, a dot or a slash beside it does not shield it). A host name's first label is a name too.
///   A name of fewer than three characters, and the generic account names (`root`, `admin`, `administrator`,
///   `user`, `users`, `guest`, `runner`, `default`, `public`, `home`, `localhost`), are not removed: they identify no
///   one and are everyday words in the text.
///
/// It allocates (it runs on a copy, never in a frame), but everything it matches against is prepared once, when it is
/// made.
class Redactor {
public:
	Redactor() = default;
	explicit Redactor(const RedactionInputs &inputs);

	/// The redaction of `text`. A reader of a text that was cut gives `unsure_bytes`: how much of its end is only there so
	/// that a private value which begins before it is known. Nothing that begins in that end is in the answer.
	Redaction redact(std::string_view text, std::size_t unsure_bytes = 0) const;

private:
	struct Root {
		/// The folder's path, slashes forward, without a trailing slash; folded to lower case for a Windows path.
		std::string path;
		bool any_case = false;
		RedactionKind kind = RedactionKind::PROJECT_PATH;
	};
	struct Name {
		/// Folded to lower case.
		std::string text;
		RedactionKind kind = RedactionKind::USER_NAME;
	};

	void add_root(std::string_view folder, RedactionKind kind);
	void add_name(std::string_view name, RedactionKind kind);

	/// Where `root`'s folder ends in `text` when the path at `at` starts with it (either slash, a run of them as one,
	/// and any case for a Windows folder), or 0 when it does not. The folder must end there: at a slash, or where the
	/// path does.
	static std::size_t root_end(std::string_view text, std::size_t at, const Root &root);
	std::size_t match_path(std::string_view text, std::size_t at, bool is_cut, Redaction &out) const;
	std::size_t match_name(std::string_view text, std::size_t at, Redaction &out) const;

	/// Longest first, so a folder inside another wins.
	std::vector<Root> roots_;
	/// Longest first, so a longer name is not cut short by a shorter one it starts with.
	std::vector<Name> names_;
};

} // namespace gubbins::logic
