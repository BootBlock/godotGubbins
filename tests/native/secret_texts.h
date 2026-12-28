#pragma once

#include <cstddef>
#include <random>
#include <string>
#include <string_view>
#include <vector>

/// Texts in which something follows a secret name, for each place that the redactor guards: the same ones in each run.
class SecretTexts {
public:
	/// Stands in every value and nowhere before one. No rule but the one for secret names knows it.
	static constexpr std::string_view MARKER = "wombat";
	static constexpr int ROUNDS = 20'000;

	static bool shows(std::string_view text) { return text.find(MARKER) != std::string_view::npos; }

	static const std::vector<std::string> &names() {
		static const std::vector<std::string> list{ "password", "Password", "PASSWORD", "dbPassword", "DBPassword", "db_password", "DB_PASSWORD",
			"dbpassword", "PassWord", "pass_word", "password2", "user.password", "passwd", "pwd", "passphrase", "secret", "client-secret", "token",
			"tokens", "authToken", "APIToken", "auth_token", "OAuth2Token", "api_key", "apiKey", "APIKey", "api-key", "API key", "x-api-key", "apikey",
			"access_key", "private key", "encryption_key", "script_encryption_key", "credentials", "Authorization", "token_value" };
		return list;
	}

	/// One entry, of one line or several.
	std::string next() {
		static const std::vector<std::string> BEFORE{ "", "Can't log in, ", "5\" screen, ", "{\"level\": 2, ", "[", "(", "\\\"", "it's `",
			"https://example.com/?a=1&", "--", "data[", "\xE2\x80\xA2", "#1 output: ", "a\nb ", "<token> ", "at res://a.gd:7 ", "https://joe:pw@example.com/ ", "\\r\\n" };
		static const std::vector<std::string> QUOTES{ "", "\"", "'", "`", "\\\"", "\\\\\\\"", "&\"", "\xE2\x80\x9C" };
		static const std::vector<std::string> SEPARATORS{ ":", "=", ": ", " = ", " := ", " == ", " => ", "=>", "\t: ", " != ", " += ", ": String = ",
			" (res://net/a.gd:12): ", " (dev server): ", "[index] = ", " value: ", " is: ", ":\n", ": |\n  ", " = \\\n", ":\r\n\r\n" };
		const std::string &quote = one_of(QUOTES);
		return one_of(BEFORE) + quote + one_of(names()) + quote + one_of(SEPARATORS) + noise() + std::string(MARKER) + noise() + std::string(MARKER) + noise();
	}

private:
	const std::string &one_of(const std::vector<std::string> &list) { return list[random_() % list.size()]; }

	/// What could make a reader of values think that this one ends.
	std::string noise() {
		static const std::vector<std::string> PIECES{ "\"", "'", "`", "\\", "\\\"", "[", "]", "{", "}", "(", ")", ",", ";", ":", "=", " ", "\t", "\n",
			"\r\n", "\n\n", "\n\x1e", "a", "7", "<", ">", "|", "/", "@", "<token>", "<secret>", "\"\"\"", "\xE2\x80\x9C", "\xC3\xA9", "://", "true",
			"\nERROR: ", "\n   at: f (a.cpp:1)", "[hidden: the rest of this entry after the word token]", "level = 2, " };
		std::string text;
		for (std::size_t count = random_() % 7; count > 0; --count) {
			text += one_of(PIECES);
		}
		return text;
	}

	std::mt19937 random_{ 20'261'228 };
};
