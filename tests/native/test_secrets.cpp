// Pins what the redactor takes for a secret. The rule is one sentence: after a secret name and a colon or an equals sign,
// no character of the rest of the line leaves, and none of the rest of the message where a quote or a bracket is open. The
// regressions each catches: a value shown in part because a quote, a bracket, a line end or a cut came where nobody thought
// of it; a name that is not known in another spelling; an everyday word taken for a secret; a message that hides the next
// one; a JSON file that no longer is JSON; and a time that grows with the square of a line's length.
#include <doctest/doctest.h>

#include <chrono>
#include <cstddef>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "core/logic/redactor.h"
#include "core/logic/secrets.h"

using gubbins::logic::is_secret_name;
using gubbins::logic::Redaction;
using gubbins::logic::Redactor;

namespace {

/// What no answer may show. No rule but the one for secrets knows it.
const std::string MARKER = "wombat";

std::string redacted(std::string_view text, std::size_t unsure = 0) {
	return Redactor().redact(text, unsure).text;
}

bool shows(const std::string &text) {
	return text.find(MARKER) != std::string::npos;
}

/// Picks parts of a text, the same ones in each run.
class Parts {
public:
	const std::string &one_of(const std::vector<std::string> &list) { return list[random_() % list.size()]; }
	std::size_t below(std::size_t limit) { return random_() % limit; }
	/// Anything that could confuse a reader of quotes and brackets, on one line.
	std::string noise() {
		static const std::vector<std::string> PIECES{ "\"", "'", "`", "\\", "\\\"", "\\\\", "[", "]", "{", "}", "(", ")", ",", ";", ":", "=",
			" ", "\t", "a", "7", "<", ">", "&", "^", "|", "/", "@", "<token>", "<secret>", "\"\"\"", "\xE2\x80\x9C", "\xC3\xA9", "://", "true" };
		std::string text;
		for (std::size_t count = below(7); count > 0; --count) {
			text += one_of(PIECES);
		}
		return text;
	}

private:
	std::mt19937 random_{ 20'261'228 };
};

const std::vector<std::string> NAMES{ "password", "Password", "PASSWORD", "dbPassword", "DBPassword", "db_password", "DB_PASSWORD", "dbpassword",
	"PassWord", "pass_word", "password2", "user.password", "passwd", "pwd", "passphrase", "secret", "client-secret", "token", "tokens", "authToken",
	"APIToken", "auth_token", "OAuth2Token", "api_key", "apiKey", "APIKey", "api-key", "API key", "x-api-key", "apikey", "access_key", "private key",
	"encryption_key", "script_encryption_key", "credentials", "Authorization", "token_value" };
const std::vector<std::string> SEPARATORS{ ":", "=", ": ", " = ", " := ", " == ", " => ", "=>", "\t: ", " != ", " += ", ": String = " };

} // namespace

TEST_CASE("nothing of a line leaves after a secret name") {
	Parts parts;
	const std::vector<std::string> quotes{ "", "\"", "'", "`", "\\\"", "\\\\\\\"", "&\"", "\xE2\x80\x9C" };
	const std::vector<std::string> before{ "", "{", "{\"a\": 1, ", "x ", "[", "https://example.com/?a=1&", "(", "--", "#12 output: ", "data[", "\xE2\x80\xA2" };
	for (int round = 0; round < 40'000; ++round) {
		const std::string &quote = parts.one_of(quotes);
		const std::string text = parts.one_of(before) + quote + parts.one_of(NAMES) + quote + parts.one_of(SEPARATORS) + parts.noise() +
				MARKER + parts.noise() + MARKER + parts.noise();
		const std::string done = redacted(text);
		REQUIRE_MESSAGE(!shows(done), text << "  ->  " << done);
	}
}

TEST_CASE("nothing of a message leaves after a secret name where a quote or a bracket is open") {
	Parts parts;
	// Each opens something in the value, and the noise after it is of a kind that cannot close it.
	const std::vector<std::string> opened{ "\"", "'", "`", "[", "{", "(", "{\"a\": [", "[\"]\", ", "['}', ", "\"a\\\" ", "\"\"\"a\" ", "{\"b\": \"}\", ", "[\"\\\"]\", " };
	const std::vector<std::string> plain{ "", " ", "a", "a, b", ": 1,", "\xC3\xA9", "7 = 7" };
	for (int round = 0; round < 40'000; ++round) {
		std::string text = parts.one_of(NAMES) + parts.one_of(SEPARATORS) + parts.one_of(opened) + parts.one_of(plain);
		for (std::size_t lines = 1 + parts.below(3); lines > 0; --lines) {
			text += parts.one_of({ "\n", "\r\n", "\n\n" }) + parts.one_of(plain) + MARKER + parts.one_of(plain);
		}
		const std::string done = redacted(text);
		REQUIRE_MESSAGE(!shows(done), text << "  ->  " << done);
	}
}

TEST_CASE("a value that begins on the next line goes too") {
	for (const char *text : { "password:\nwombat", "password:\n\n  wombat", "password: |\n  wombat", "password: >-\n  wombat", "password = \\\nwombat", "\"password\":\r\n\t\"wombat\"" }) {
		CHECK_MESSAGE(!shows(redacted(text)), text);
	}
}

TEST_CASE("a cut shows no more of a secret than the whole text") {
	const std::vector<std::string> texts{
		"start {\"level\": 2, \"password\": {\"value\": \"" + MARKER + "\",\n\"b\": \"" + MARKER + "\"}} end",
		"password=" + MARKER + "\nnext\ntoken: [\"" + MARKER + "\", \"" + MARKER + "\"]\nlast",
		"key -----BEGIN RSA PRIVATE KEY-----\n" + MARKER + "\n" + MARKER + "\n-----END RSA PRIVATE KEY----- after",
		"at ftp://joe:" + MARKER + "@example.com/files and Bearer 7" + MARKER + " end",
	};
	for (const std::string &text : texts) {
		CHECK_MESSAGE(!shows(redacted(text)), text);
		for (std::size_t length = 0; length <= text.size(); ++length) {
			const std::string_view part = std::string_view(text).substr(0, length);
			for (const std::size_t unsure : { 0, 1, 9, 30 }) {
				// An address or a key is only known by what comes after it, so those need the unsure end.
				if (unsure < 30 && text.starts_with("at ftp")) {
					continue;
				}
				CHECK_MESSAGE(!shows(redacted(part, unsure)), part << " with " << unsure);
			}
		}
	}
}

TEST_CASE("a private key, an address with a password and a header key need no name") {
	CHECK(redacted("a -----BEGIN PRIVATE KEY-----\nMIIE/wombat\n-----END PRIVATE KEY----- b") == "a <token> b");
	CHECK(redacted("a -----BEGIN OPENSSH PRIVATE KEY-----\\nMIIE/wombat\\n") == "a <token>");
	CHECK(redacted("-----BEGIN PUBLIC KEY-----\nMIIE\n-----END PUBLIC KEY-----").find("MIIE") != std::string::npos);
	CHECK(redacted("open https://joe:wom/b@t@example.com/a?b=c now") == "open https://<token>@example.com/a?b=c now");
	const std::string plain = "see https://example.com:8080/a and res://icon" + std::string(1, '@') + "2x.png";
	CHECK(redacted(plain) == plain);
	CHECK(redacted("sent Bearer hunter2 and basic am9lOnN3b3JkZmlzaA== back") == "sent Bearer <token> and basic <token> back");
	CHECK(redacted("the bearer of news and a Basic attack") == "the bearer of news and a Basic attack");
}

TEST_CASE("the words of a name say whether it is a secret, in every spelling") {
	for (const std::string &name : NAMES) {
		CHECK_MESSAGE(is_secret_name(name), name);
	}
	for (const char *name : { "tokenizer", "Tokenizer", "tokenize", "keyboard", "author", "Authors", "passed", "passes", "bypass", "pass", "secretary",
				 "key", "monkey", "position", "compass_word", "public_key", "api", "keys", "accessory", "name", "text", "" }) {
		CHECK_FALSE_MESSAGE(is_secret_name(name), name);
	}
}

TEST_CASE("an ordinary line stays as it is") {
	for (const char *text : {
				 "Tokenizer: fast, keyboard = on, author: Ada, passed: 12",
				 "the \"password\" is wrong",
				 "token count: 5",
				 "   at: _ready (res://ui/password_field.gd:12)\n   at: open (res://token.gd:7)",
				 "Unexpected token in line 4",
				 "position = (1, 2), basic = [1, 2]",
				 "\xE2\x86\x92 12:30:45 {\"a\": \"it's\"}",
		 }) {
		CHECK(redacted(text) == text);
	}
	CHECK(redacted("password=a, level=2\nnext line") == "password=<token>\nnext line");
	CHECK(redacted("{\"level\": 2, \"password\": \"a\"}") == "{\"level\": 2, \"password\": <token>");
}

TEST_CASE("a sign beside a private value does not shield it") {
	const Redactor rules({ {}, {}, { "marigold" }, {} });
	for (const char *text : { "\xE2\x80\x9Cmarigold\xE2\x80\x9D", "\xE2\x86\x92marigold\xE2\x80\xA6", "\xEF\xBF\xBDmarigold\xEF\xBF\xBD", "\xC2\xABmarigold\xC2\xBB", "\xF0\x9F\x8C\xBCmarigold" }) {
		CHECK_MESSAGE(rules.redact(text).text.find("marigold") == std::string::npos, text);
	}
	CHECK(rules.redact("\xC3\xA9marigold marigold\xC3\xA9").counts == Redaction().counts);
}

TEST_CASE("a text may pass twice") {
	for (const char *text : { "password=wombat", "{\"a\": \"password=wombat\"}", "token: [\nwombat", "a -----BEGIN PRIVATE KEY-----\nx" }) {
		const Redaction once = Redactor().redact(text);
		const Redaction twice = Redactor().redact(once.text);
		CHECK(once.total() == 1);
		CHECK(twice.total() == 0);
		CHECK(twice.text == once.text);
	}
	CHECK(redacted("password = <secret>") == "password = <secret>");
	CHECK_FALSE(shows(redacted("password = <secret>wombat")));
}

TEST_CASE("a message hides nothing of the next one") {
	const Redaction done = Redactor().redact_each("Unexpected token: [\n\x1eplain\n\x1eUnexpected token: ]\n\x1elast", "\n\x1e");
	CHECK(done.text == "Unexpected token: <token>\n\x1eplain\n\x1eUnexpected token: <token>\n\x1elast");
	CHECK(done.total() == 2);
	CHECK(Redactor().redact_each("", "\n").text.empty());
}

TEST_CASE("a JSON text is still JSON, and only the secret values of it go") {
	const auto json = [](std::string_view text) { return Redactor({ {}, {}, { "marigold" }, {} }).redact_json(text).text; };
	CHECK(json(R"({"level":2,"password":"a\"b","next":"x"})") == R"({"level":2,"password":"<token>","next":"x"})");
	CHECK(json("{\"token\": {\"a\": [1, \"]}\"]},\n\t\"b\": 1}") == "{\"token\": \"<token>\",\n\t\"b\": 1}");
	CHECK(json(R"({"pin_token":12,"b":[true],"api_key":null})") == R"({"pin_token":"<token>","b":[true],"api_key":"<token>"})");
	// What one string says hides nothing of the next, and its escapes are read.
	CHECK(json(R"(["password=\"a\nb", "b\\n", "\nmarigold"])") == R"(["password=<token>", "b\\n", "\n<user>"])");
	CHECK(json(R"({"marigold":"\u00e9 \\\" "})") == R"({"<user>":"\u00e9 \\\" "})");
	CHECK(json("") == "");
}

TEST_CASE("a long line takes a time that grows with its length") {
	std::vector<std::string> pieces{ "a", ":", "token=", "://", "[]:", "\"'", "Bearer ", "-----BEGIN ", "password ", "x@y:" };
	for (const std::string &piece : pieces) {
		std::string text;
		text.reserve(std::size_t{ 1 } << 20);
		while (text.size() < (std::size_t{ 1 } << 20)) {
			text += piece;
		}
		const auto start = std::chrono::steady_clock::now();
		const std::size_t size = redacted(text).size();
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
		MESSAGE(piece << ": " << ms << " ms, " << size << " bytes left");
		// 1 MiB with a square of its length would take minutes.
		CHECK(ms < 5'000);
	}
}
