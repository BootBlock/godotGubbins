// Pins the redactor on a corpus built at run time from synthetic parts (so no file of the repository holds a path, an
// address or a name the personal-data scan refuses). The regressions each catches: a project path left absolute, or
// rewritten with backslashes, or compared with regard to case on Windows, or lost where the project's folder has a
// space in its name; a user data path not rewritten to user://; a path outside the project that survives in part (a
// folder name with a space in it, a network path, a home folder on Linux, macOS or Android, a path inside an error
// message or a quote); a Godot node path under /root taken for the root user's home, or the root user's home kept; a
// user or host name that survives in a node path or a message, or one matched inside a longer word; a generic account
// name removed from the text; an email address, an IPv4 or IPv6 address or a token-like string that survives; a time, a
// version, a res:// path, a documentation link or a long CamelCase name taken for an address or a token
// (over-redaction); and counts by kind that do not match what was done.
#include <doctest/doctest.h>

#include <cstddef>
#include <numeric>
#include <string>
#include <vector>

#include "core/logic/redactor.h"

using gubbins::logic::Redaction;
using gubbins::logic::RedactionInputs;
using gubbins::logic::RedactionKind;
using gubbins::logic::Redactor;

namespace {

// Synthetic parts, assembled at run time.
const std::string BACKSLASH(1, '\\');
const std::string DRIVE = std::string(1, 'D') + ":";
const std::string USER = "zorbled";
const std::string HOST_LABEL = std::string("WORK") + "BOX-" + "7Q2";
const std::string HOST = HOST_LABEL + ".lan";
const std::string HOME_ROOT = "/" + std::string("ho") + "me";
const std::string MAC_ROOT = "/" + std::string("Us") + "ers";
const std::string PROJECT = DRIVE + "/Work/Sample Game";
const std::string USER_DATA = DRIVE + "/" + "Us" + "ers/" + USER + "/AppData/Roaming/Godot/app_userdata/Sample";
const std::string EMAIL = "ada" + std::string(".") + "quill" + "@" + "mail" + ".example" + ".org";
const std::string IPV4 = std::string("192") + ".168." + "4.27";
const std::string IPV6 = std::string("fe80") + "::1ff:fe23:4567:890a";
const std::string HEX_TOKEN = std::string("9f86d081884c7d659a2feaa0c55ad015") + "a3bf4f1b2b0b822cd15d6c15b0f00a08";
const std::string GITHUB_TOKEN = std::string("gh") + "p_" + "A1b2C3d4E5f6G7h8I9j0K1l2M3n4O5p6Q7r8";
const std::string MIXED_TOKEN = std::string("q8ZtR3vXw9") + "Lm2Kp7Bn4Yd6Hs1";
const std::string UUID = std::string("3f2504e0") + "-4f89-11d3-9a0c-" + "0305e82c3301";

Redactor redactor() {
	RedactionInputs inputs;
	inputs.project_dir = PROJECT + "/";
	inputs.user_dir = USER_DATA;
	inputs.user_names = { USER, "root" };
	inputs.host_names = { HOST };
	return Redactor(inputs);
}

/// `parts` joined by backslashes, as Windows writes a path.
std::string windows(const std::vector<std::string> &parts) {
	std::string path;
	for (const std::string &part : parts) {
		path += (path.empty() ? "" : BACKSLASH) + part;
	}
	return path;
}

/// What `done` counted of `kind`.
std::size_t count(const Redaction &done, RedactionKind kind) {
	return done.counts[static_cast<std::size_t>(kind)];
}

/// What `done` counted of every kind.
std::size_t total(const Redaction &done) {
	return std::accumulate(done.counts.begin(), done.counts.end(), std::size_t{ 0 });
}

bool contains(const std::string &text, const std::string &part) {
	return text.find(part) != std::string::npos;
}

} // namespace

TEST_CASE("a path inside the project becomes res://, with either slash, in any case, its folder's space and all") {
	const Redactor rules = redactor();
	Redaction done = rules.redact("Loaded " + windows({ DRIVE, "Work", "Sample Game", "levels", "arena.tscn" }) + ".");
	CHECK(done.text == "Loaded res://levels/arena.tscn.");
	CHECK(count(done, RedactionKind::PROJECT_PATH) == 1);
	CHECK(total(done) == 1);
	done = rules.redact("at " + std::string(1, 'd') + ":/work/SAMPLE GAME/player/player.gd:42");
	CHECK(done.text == "at res://player/player.gd:42");
	done = rules.redact("(" + PROJECT + ")");
	CHECK(done.text == "(res://)");
	// A folder that only starts like the project's is outside it.
	done = rules.redact("in " + PROJECT + "s/old/file.gd");
	CHECK(done.text == "in <outside project>");
	CHECK(count(done, RedactionKind::OUTSIDE_PATH) == 1);
}

TEST_CASE("a path inside the user data folder becomes user://") {
	const Redaction done = redactor().redact("saved to " + USER_DATA + "/saves/slot_1.tres and logged");
	CHECK(done.text == "saved to user://saves/slot_1.tres and logged");
	CHECK(count(done, RedactionKind::USER_PATH) == 1);
	CHECK_FALSE(contains(done.text, USER));
}

TEST_CASE("every other absolute path is <outside project>, whole, on every platform") {
	const Redactor rules = redactor();
	const std::string spaced = windows({ DRIVE, "Us" + std::string("ers"), "Ada Quill", "Documents", "notes.txt" });
	CHECK(rules.redact("read " + spaced + " twice").text == "read <outside project> twice");
	const std::string network = BACKSLASH + BACKSLASH + "fileserver" + BACKSLASH + "share" + BACKSLASH + "x.png";
	CHECK(rules.redact("from " + network).text == "from <outside project>");
	CHECK(rules.redact("from //fileserver/share/x.png").text == "from <outside project>");
	CHECK(rules.redact("in " + HOME_ROOT + "/ada/.local/share/godot/x").text == "in <outside project>");
	CHECK(rules.redact("in " + MAC_ROOT + "/ada/Library/Application Support/Godot/x.cfg").text ==
			"in <outside project>");
	CHECK(rules.redact("in /data/user/0/org.example.game/files/x.dat").text == "in <outside project>");
	CHECK(rules.redact("in /storage/emulated/0/Download/x").text == "in <outside project>");
	CHECK(rules.redact("in ~/projects/x").text == "in <outside project>");
	// A path inside an error message ends at its quote; the message around it survives.
	const Redaction error =
			rules.redact("ERROR: Cannot open file '" + windows({ DRIVE, "Temp", USER, "save.dat" }) + "'.");
	CHECK(error.text == "ERROR: Cannot open file '<outside project>'.");
	CHECK(count(error, RedactionKind::OUTSIDE_PATH) == 1);
	CHECK(count(error, RedactionKind::USER_NAME) == 0);
	// Two paths with a space between are two.
	CHECK(rules.redact(HOME_ROOT + "/a/b " + HOME_ROOT + "/c/d").text == "<outside project> <outside project>");
}

TEST_CASE("a node path under /root is kept, the root user's home is not, and names in a node path go") {
	const Redactor rules = redactor();
	CHECK(rules.redact("node /root/Main/Player:position.x moved").text == "node /root/Main/Player:position.x moved");
	CHECK(rules.redact("at /root/.cache/godot/shader_cache").text == "at <outside project>");
	const Redaction named = rules.redact("freed /root/Main/" + USER + "_ghost/Weapon twice");
	CHECK(named.text == "freed /root/Main/<user>_ghost/Weapon twice");
	CHECK(count(named, RedactionKind::USER_NAME) == 1);
	// "root" is a generic account name: never removed.
	CHECK(count(named, RedactionKind::OUTSIDE_PATH) == 0);
}

TEST_CASE("user and host names go as whole words in any case, and nowhere inside a longer word") {
	const Redactor rules = redactor();
	Redaction done = rules.redact("Built by " + USER + " on " + HOST_LABEL + "; " + HOST + " answered.");
	CHECK(done.text == "Built by <user> on <host>; <host> answered.");
	CHECK(count(done, RedactionKind::USER_NAME) == 1);
	CHECK(count(done, RedactionKind::HOST_NAME) == 2);
	done = rules.redact("ZORBLED said, and " + USER + "s and pre" + USER + " stayed.");
	CHECK(done.text == "<user> said, and " + USER + "s and pre" + USER + " stayed.");
}

TEST_CASE("email and IP addresses go; times, versions and ratios stay") {
	const Redactor rules = redactor();
	const Redaction done = rules.redact("Mail " + EMAIL + ", ping " + IPV4 + " or [" + IPV6 + "]:8080 or ::1.");
	CHECK(done.text == "Mail <email>, ping <ip address> or [<ip address>]:8080 or <ip address>.");
	CHECK(count(done, RedactionKind::EMAIL) == 1);
	CHECK(count(done, RedactionKind::IP_ADDRESS) == 3);
	const std::string kept = "At 12:30:45 on Godot 4.8.1, 3/4 of frames, ratio 16:9, call Node::get_child.";
	CHECK(rules.redact(kept).text == kept);
	CHECK(total(rules.redact(kept)) == 0);
}

TEST_CASE("token-like strings go; identifiers, res:// paths and documentation links stay") {
	const Redactor rules = redactor();
	const Redaction done = rules.redact("hash " + HEX_TOKEN + " key " + GITHUB_TOKEN + " id " + UUID + " bearer " +
			MIXED_TOKEN + " password=hunter2 api_key: \"abc\"");
	CHECK(done.text ==
			"hash <token> key <token> id <token> bearer <token> password=<token> api_key: \"<token>\"");
	CHECK(count(done, RedactionKind::TOKEN) == 6);
	const std::string kept = "See res://addons/gubbins/rules/core/01_cpu_script.tres and "
							 "https://docs.godotengine.org/en/stable/tutorials/performance/index.html for "
							 "PhysicsServer3DRenderingServerExtension4 and Enemy01SpawnPointNorthWest2 and "
							 "gubbins_modules_diagnose_enabled, compiles_specialisation and GPU-COMPILE-001.";
	CHECK(rules.redact(kept).text == kept);
}

TEST_CASE("a secret goes whole where its name or its value is in quotes") {
	const Redactor rules = redactor();
	const auto text = [&rules](const std::string &given) { return rules.redact(given).text; };
	const std::string mark = text("password=swordfish").substr(9);
	CHECK(text(R"({"password":"swordfish","level":2})") == R"({"password":")" + mark + R"(","level":2})");
	CHECK(text(R"({\"api_key\": \"sword \\\"fish\",\"level\":2})") == R"({\"api_key\": \")" + mark + R"(\",\"level\":2})");
	CHECK(text("'token' = 'two words' here") == "'token' = '" + mark + "' here");
	CHECK(text("password: \"two words\nnext line") == "password: \"" + mark + "\nnext line");
	// The quote after the colon ends the label, not the value.
	CHECK(text(R"(["Password:", "Name:"])") == R"(["Password:", "Name:"])");
	CHECK(text(R"(["Password:", 1, 2])") == R"(["Password:", 1, 2])");
	CHECK(text(R"({"password":"abc\\","level":2})") == R"({"password":")" + mark + R"(","level":2})");
	CHECK(text(R"({"token":["abc","d]ef"],"level":2})") == R"({"token":)" + mark + R"(,"level":2})");
	CHECK(text(R"({"accessToken":"abc"})") == R"({"accessToken":")" + mark + R"("})");
	CHECK(text("dbPassword=abc privateKey=abc db_password=abc") == "dbPassword=" + mark + " privateKey=" + mark + " db_password=" + mark);
	CHECK(text("password=`two words`") == "password=`" + mark + "`");
	CHECK(text("tokens: 5, Tokenizer: fast") == "tokens: 5, Tokenizer: fast");
	CHECK(text("the \"password\" is wrong") == "the \"password\" is wrong");
	const Redaction again = rules.redact(text(R"({"password":"swordfish"})"));
	CHECK(total(again) == 0);
	CHECK(contains(again.text, mark));
}

TEST_CASE("nothing that begins in the unsure end of a cut text is left") {
	const Redactor rules = redactor();
	const std::string sure = "0123456789 ";
	CHECK(rules.redact(sure + "built by " + USER, 9 + USER.size()).text == sure);
	// What begins before that end is known by what the end has of it.
	CHECK(rules.redact(sure + USER, 2).text == sure + rules.redact(USER).text);
	CHECK(rules.redact("ab\xC3\xA9", 1).text == "ab");
	CHECK(rules.redact("abc", 9).text.empty());
}

TEST_CASE("a corpus of every kind keeps nothing personal and every project path") {
	const Redactor rules = redactor();
	const std::vector<std::string> personal{ USER, HOST_LABEL, EMAIL, "mail.example", IPV4, IPV6, HEX_TOKEN,
		GITHUB_TOKEN, MIXED_TOKEN, UUID, "Ada Quill", "/ada/", "fileserver", "hunter2" };
	std::string corpus;
	corpus += "E 0:00:01:234 load: Cannot load " + windows({ DRIVE, "Us" + std::string("ers"), "Ada Quill",
														   "Desktop", "level.tscn" }) + "\n";
	corpus += "Owner: " + USER + " <" + EMAIL + ">, machine " + HOST + ", from " + IPV4 + "\n";
	corpus += "Node /root/Main/Players/" + USER + " freed; scene " + PROJECT + "/levels/arena.tscn\n";
	corpus += "Cache " + MAC_ROOT + "/ada/Library/Caches/x and " + HOME_ROOT + "/ada/.config/godot\n";
	corpus += "Device /data/user/0/org.example.game/files and " + BACKSLASH + BACKSLASH + "fileserver" + BACKSLASH +
			"builds\n";
	corpus += "Secrets: token=" + GITHUB_TOKEN + " sha " + HEX_TOKEN + " " + MIXED_TOKEN + " " + UUID +
			" password: hunter2 at [" + IPV6 + "]\n";
	corpus += "Script " + windows({ DRIVE, "WORK", "Sample Game", "player", "player.gd" }) + ":88 and " + USER_DATA +
			"/logs/godot.log\n";
	const Redaction done = rules.redact(corpus);
	for (const std::string &part : personal) {
		CHECK_MESSAGE(!contains(done.text, part), "survived: " << part);
	}
	CHECK(contains(done.text, "scene res://levels/arena.tscn"));
	CHECK(contains(done.text, "Script res://player/player.gd:88"));
	CHECK(contains(done.text, "user://logs/godot.log"));
	CHECK(contains(done.text, "Node /root/Main/Players/<user> freed"));
	CHECK(count(done, RedactionKind::PROJECT_PATH) == 2);
	CHECK(count(done, RedactionKind::USER_PATH) == 1);
	CHECK(count(done, RedactionKind::EMAIL) == 1);
	CHECK(count(done, RedactionKind::IP_ADDRESS) == 2);
	CHECK(count(done, RedactionKind::TOKEN) == 5);
}
