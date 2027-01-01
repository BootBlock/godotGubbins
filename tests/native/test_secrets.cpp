// Pins what the redactor takes for a secret. The rule is one sentence: after a secret name and a colon or an equals sign,
// no character of the rest of the entry leaves. The regressions each catches: a value shown in part because a quote, a
// bracket, a line end or a cut came where nobody thought of it; a name that is not known in another spelling; an everyday
// word taken for a secret; an entry that hides the next one; a JSON file that no longer is JSON; and a time that grows with
// the square of a text's length.
#include <doctest/doctest.h>

#include <chrono>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "core/logic/redactor.h"
#include "core/logic/secrets.h"
#include "secret_texts.h"

using gubbins::logic::is_secret_name;
using gubbins::logic::Redaction;
using gubbins::logic::Redactor;
using gubbins::logic::TextEntries;

namespace {

const std::string MARKER(SecretTexts::MARKER);
const std::string TOKEN_HIDDEN = "[hidden: the rest of this entry after the word token]";
const std::string PASSWORD_HIDDEN = "[hidden: the rest of this entry after the word password]";

std::string redacted(std::string_view text, std::size_t unsure = 0) {
	return Redactor().redact(text, unsure).text;
}

bool shows(const std::string &text) {
	return SecretTexts::shows(text);
}

} // namespace

TEST_CASE("a property is private where one of its parts has a secret name") {
	CHECK(gubbins::logic::has_secret_name("login:password"));
	CHECK(gubbins::logic::has_secret_name("api_key"));
	CHECK(gubbins::logic::has_secret_name("token:x"));
	CHECK_FALSE(gubbins::logic::has_secret_name("position:x"));
	CHECK_FALSE(gubbins::logic::has_secret_name(""));
}

TEST_CASE("nothing of an entry leaves after a secret name") {
	SecretTexts texts;
	for (int round = 0; round < 2 * SecretTexts::ROUNDS; ++round) {
		const std::string text = texts.next();
		const std::string done = redacted(text);
		REQUIRE_MESSAGE(!shows(done), text << "  ->  " << done);
	}
}

TEST_CASE("the values that readers found a way to are hidden") {
	for (const char *text : {
				 "Can't log in, password='abc\nwombat'",
				 "5\" password=\"abc\nwombat\"",
				 "token = [a)\nwombat]",
				 "it's 'password: abc\nwombat'",
				 "password: <token>\"\nwombat\"",
				 "password: |\n  abc\n  wombat",
				 "var password := \"\"\"\nabc\n\nwombat\n\"\"\"",
				 "{\"secret\": {\n \"user\": \"joe\",\n \"value\": \"wombat\"",
				 "\"password=\"wombat\"\"",
				 "[\"password=\\\"wombat\\\"\"]",
				 "{\"password\": &\"wombat\"}",
				 "token: Bearer wombat",
				 "{\"token\":[\"a\\\"]\",\"wombat\"]}",
				 "Password for joe: wombat",
				 "Token (dev): wombat",
				 "${API_KEY}=wombat",
				 "Token (dev server): wombat",
				 "Token [dev]: wombat",
				 "Token value: wombat",
				 "Session token is: wombat",
				 "tokens[index] = wombat",
				 "password (login.gd:12): wombat",
				 "password login.gd:12 = wombat",
				 "password: login.gd:12 wombat",
				 "token (res://net/a.gd:12): wombat",
				 "a \\\"host: x\\r\\nauthorization: Digest wombat\\\"",
				 "\\napi_key=wombat",
				 "sessionkey=wombat",
				 "see res://a.tscn and https://joe:wombat@example.com/a?token=wombat",
				 "password = <secret>wombat",
				 "password=[hidden: the rest of this entry after the word wombat]",
		 }) {
		CHECK_MESSAGE(!shows(redacted(text)), text);
	}
}

TEST_CASE("a mark says what is gone, and after which word") {
	CHECK(redacted("password=a, level=2\nnext line") == "password=" + PASSWORD_HIDDEN);
	CHECK(redacted("{\"level\": 2, \"userToken\": \"a\"}") == "{\"level\": 2, \"userToken\": " + TOKEN_HIDDEN);
	CHECK(redacted("x-api-keys: a") == "x-api-keys: [hidden: the rest of this entry after the word api_key]");
	CHECK(redacted("Enter the password:\n") == "Enter the password:\n");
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
			for (const std::size_t unsure : { 0U, 1U, 9U, 30U }) {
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
	const std::string plain = "see https://example.com:8080/a and res://icon.png";
	CHECK(redacted(plain) == plain);
	CHECK(redacted("sent Bearer hunter2 and basic am9lOnN3b3JkZmlzaA== back") == "sent Bearer <token> and basic <token> back");
	CHECK(redacted("the bearer of news and a Basic attack") == "the bearer of news and a Basic attack");
}

TEST_CASE("the words of a name say whether it is a secret, in every spelling") {
	for (const std::string &name : SecretTexts::names()) {
		CHECK_MESSAGE(is_secret_name(name), name);
	}
	for (const char *name : { "tokenizer", "Tokenizer", "tokenize", "keyboard", "author", "Authors", "passed", "passes", "bypass", "pass", "secretary",
				 "key", "monkey", "position", "compass_word", "public_key", "api", "keys", "accessory", "token_count", "tokenPosition", "monkeys", "hockey", "name", "text", "" }) {
		CHECK_FALSE_MESSAGE(is_secret_name(name), name);
	}
}

TEST_CASE("an ordinary line stays as it is") {
	for (const char *text : {
				 "Tokenizer: fast, keyboard = on, author: Ada, passed: 12",
				 "the \"password\" is wrong",
				 "token count: 5",
				 "   at: _ready (res://ui/password_field.gd:12)\n   at: open (res://token.gd:7)",
				 "    refresh_token (res://net/client.gd:12)\n    _on_password_submitted (res://main.gd:3)",
				 "  PasswordField (LineEdit) res://ui/field.gd, 2 children",
				 "  text_submitted -> <Node /root/Main/Auth>._on_x",
				 "  password_length = 8",
				 "Unexpected token in line 4",
				 "position = (1, 2), basic = [1, 2]",
				 "token_count = 5, secret_size = 3",
				 "\xE2\x86\x92 12:30:45 {\"a\": \"it's\"}",
		 }) {
		CHECK(redacted(text) == text);
	}
}

TEST_CASE("a sign beside a private value does not shield it") {
	const Redactor rules({ {}, {}, { "marigold" }, {} });
	for (const char *text : { "\xE2\x80\x9Cmarigold\xE2\x80\x9D", "\xE2\x86\x92marigold\xE2\x80\xA6", "\xEF\xBF\xBDmarigold\xEF\xBF\xBD", "\xC2\xABmarigold\xC2\xBB", "\xF0\x9F\x8C\xBCmarigold" }) {
		CHECK_MESSAGE(rules.redact(text).text.find("marigold") == std::string::npos, text);
	}
	CHECK(rules.redact("\xC3\xA9marigold marigold\xC3\xA9").counts == Redaction().counts);
}

TEST_CASE("a text may pass twice") {
	for (const char *text : { "password=wombat", "{\"a\": \"password=wombat\"}", "token: [\nwombat\n]", "a -----BEGIN PRIVATE KEY-----\nx" }) {
		const Redaction once = Redactor().redact(text);
		const Redaction twice = Redactor().redact(once.text);
		CHECK(once.total() == 1);
		CHECK(twice.total() == 0);
		CHECK(twice.text == once.text);
	}
	CHECK(redacted("password = <secret>") == "password = <secret>");
}

TEST_CASE("an entry hides nothing of the next one, whatever it says") {
	TextEntries entries;
	for (const char *entry : { "Unexpected token: [", "\nplain", "\npassword=\"a\n", "last" }) {
		entries.add(entry);
	}
	TextEntries both;
	both.add("first ");
	both.add(entries);
	const Redaction done = Redactor().redact_each(both);
	CHECK(done.text == "first Unexpected token: " + TOKEN_HIDDEN + "\nplain\npassword=" + PASSWORD_HIDDEN + "last");
	CHECK(done.total() == 2);
	CHECK(Redactor().redact_each(TextEntries()).text.empty());
}

TEST_CASE("a JSON text is still JSON, and only the secret values of it go") {
	const auto json = [](std::string_view text) { return Redactor({ {}, {}, { "marigold" }, {} }).redact_json(text).text; };
	CHECK(json(R"({"level":2,"password":"a\"b","next":"x"})") == R"({"level":2,"password":"<token>","next":"x"})");
	CHECK(json("{\"token\": {\"a\": [1, \"]}\"]},\n\t\"b\": 1}") == "{\"token\": \"<token>\",\n\t\"b\": 1}");
	CHECK(json(R"({"pin_token":12,"b":[true],"api_key":null})") == R"({"pin_token":"<token>","b":[true],"api_key":"<token>"})");
	// What one string says hides nothing of the next, and its escapes are read.
	CHECK(json(R"(["password=\"a\nb", "b\\n", "\nmarigold"])") == "[\"password=" + PASSWORD_HIDDEN + R"(", "b\\n", "\n<user>"])");
	CHECK(json(R"({"marigold":"\u00e9 \\\" "})") == R"({"<user>":"\u00e9 \\\" "})");
	CHECK(json("") == "");
	SecretTexts texts;
	for (int round = 0; round < SecretTexts::ROUNDS; ++round) {
		std::string escaped;
		for (const char c : texts.next()) {
			escaped += c == '\n' ? "\\n" : c == '\r' ? "\\r" : c == '\t' ? "\\t" : c == '\x1e' ? "\\u001e" : c == '"' || c == '\\' ? std::string{ '\\', c } : std::string(1, c);
		}
		const std::string done = json("{\"a\":\"" + escaped + "\",\"b\":\"kept\"}");
		REQUIRE_MESSAGE(!shows(done), escaped << "  ->  " << done);
		REQUIRE(done.ends_with("\",\"b\":\"kept\"}"));
	}
}

TEST_CASE("a long line takes a time that grows with its length") {
	std::vector<std::string> pieces{ "a", ":", "token=", "://", "[]:", "\"'", "Bearer ", "bearer-", "basic-", "(a ", ") ", "(a) ", "((a)", "token (a) ", "-----BEGIN ", "password ", "x@y:" };
	for (const std::string &piece : pieces) {
		std::string text;
		text.reserve(std::size_t{ 1 } << 20);
		while (text.size() < (std::size_t{ 1 } << 20)) {
			text += piece;
		}
		text += ":x";
		const auto start = std::chrono::steady_clock::now();
		const std::size_t size = redacted(text).size();
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
		MESSAGE(piece << ": " << ms << " ms, " << size << " bytes left");
		// 1 MiB with a square of its length would take minutes.
		CHECK(ms < 5'000);
	}
}
