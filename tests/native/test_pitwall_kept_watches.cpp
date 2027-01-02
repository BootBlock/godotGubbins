// Pins the watches that an agent gives once for every game, against a desk of the link without an engine. The regressions each catches:
// a run that nobody judged or whose verdict is another one's and reads as held, a watch that begins where nobody wants it any more
// or never ends, and a healthy watch that begins again and loses its history. tools/pitwall_budget_check.py does the same with
// the real engine.
#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "fake_game.h"
#include "modules/remote/logic/watch_limits.h"
#include "pitwall/kept_watches.h"

using namespace gubbins::pitwall;
using namespace gubbins::remote;
using namespace gubbins::test;

namespace {

const std::string STATUS = R"({"action":"status"})";
const std::string KEEP = R"({"action":"watch","name":"budget","on":"budget","each_run":true})";
/// The arguments of the game's call for a watch of `AGENT`.
const std::string BUDGET = R"({"client":"agent","name":"budget","on":"budget"})";
constexpr const char *AGENT = "agent";

/// The kept watches without the tools around them.
struct Kept {
	explicit Kept(std::chrono::milliseconds try_again = KeptWatches::TRY_AGAIN) : watches(AGENT, links, try_again) {}

	bool keep(const std::vector<Session> &games = {}) {
		bool is_kept = false;
		watches.keep("budget", BUDGET, games, interest, is_kept);
		return is_kept;
	}
	static GameReply ask(const FakeGame &game, const KeptQuestion &question) {
		GameReply answer;
		const std::unique_ptr<GameLink> link = GameLink::open(game.session, AGENT, {}, answer);
		REQUIRE(link != nullptr);
		return link->ask("status", question.arguments);
	}
	std::string lines(const FakeGame &game) {
		const KeptQuestion question = watches.question();
		return watches.lines(game.session, question, ask(game, question));
	}

	const Interest interest;
	HeldLinks links{ AGENT };
	KeptWatches watches;
};

/// A game that this program starts. It loads until the test says otherwise, and never quits by itself.
struct OwnGame {
	explicit OwnGame(const World &world) : slow(world), tools(std::move(slow.options)) {
		CHECK_FALSE(run(tools, "figures", KEEP).is_error);
		run(tools, "session", R"({"action":"start","wait_s":1})");
		const std::int64_t process_id = slow.process_id();
		game = std::make_unique<FakeGame>(world, "main-0001");
		game->state = "not_answering";
		game->is_silent = true;
		game->hangs = true;
		game->session.process_id = process_id;
		game->session.process_start = process_start(process_id).value_or(0);
		game->session.starter = slow.value();
		REQUIRE(write_session(game->folder, game->session));
	}
	void come_to_first_frame() {
		game->is_silent = false;
		game->hangs = false;
		game->state = "running";
		REQUIRE(comes_true([this] { return !game->client_of("budget").empty(); }));
		// This program may still read the answer to that.
		REQUIRE(comes_true([this] { return has(run(tools, "session", STATUS).text, "\n  1 broken of budget. Kept watch"); }));
	}

	SlowStart slow;
	Tools tools;
	std::unique_ptr<FakeGame> game;
};

} // namespace

TEST_CASE("a watch for each run begins in every game that is found, and each status tells of it until its end") {
	const World world;
	Tools tools(world.options());
	const ToolAnswer none = run(tools, "figures", KEEP);
	CHECK_MESSAGE((!none.is_error && none.text.ends_with(" No game runs now.")), none.text);
	FakeGame one(world, "main-0001");
	const std::string status = run(tools, "session", STATUS).text;
	CHECK_MESSAGE((has(status, "\n  1 broken of budget. The watch began ") && has(status, " s after the start of the game. What came before is not known. Kept watch \"budget\", `each_run`: end it with `unwatch`.")), status);
	// A game that an agent reaches with another tool has it too, and only once.
	FakeGame two(world, "main-0002");
	run(tools, "inspect", R"({"view":"tree","game":"main-0002"})");
	CHECK_FALSE(two.client_of("budget").empty());
	CHECK(has(run(tools, "session", STATUS).text, "main-0002: running"));
	CHECK(one.begins == 1);
	CHECK(two.begins == 1);
	CHECK(run(tools, "figures", R"({"action":"watch","name":"budget","game":"main-0001","when":"fps < 9"})").text.starts_with("bad_value: The watch budget is kept"));
	const std::string over = run(tools, "figures", R"({"action":"unwatch","name":"budget"})").text;
	CHECK_MESSAGE(has(over, "2 watches ended in the games that run."), over);
	CHECK(one.client_of("budget").empty());
	CHECK_FALSE(has(run(tools, "session", STATUS).text, "Kept watch"));
	CHECK(one.begins == 1);
}

TEST_CASE("a watch for each run that no game takes is not kept, and one that a later game refuses says why") {
	const World world;
	Tools tools(world.options());
	CHECK(run(tools, "figures", R"({"action":"watch","name":"a b","on":"budget","each_run":true})").text.starts_with("bad_value: Give `name`"));
	CHECK(run(tools, "figures", R"({"action":"watch","name":"a","on":"budget","each_run":true,"run_s":60})").is_error);
	CHECK(run(tools, "figures", R"({"action":"events","name":"a","each_run":true})").is_error);
	FakeGame one(world, "main-0001");
	one.refuse("This project has no budget.");
	CHECK(run(tools, "figures", KEEP).text == "bad_value: This project has no budget.");
	CHECK_FALSE(has(run(tools, "session", STATUS).text, "Kept watch"));
	one.refuse("");
	CHECK(has(run(tools, "figures", KEEP).text, "\nmain-0001: it runs there from now on."));
	FakeGame two(world, "main-0002");
	two.refuse("This project has no budget.");
	const std::string text = run(tools, "session", R"({"action":"status","game":"main-0002"})").text;
	CHECK_MESSAGE(has(text, "\n  The watch budget did not begin in this game: This project has no budget. Kept watch"), text);
	// A call soon after it does not ask again.
	run(tools, "session", STATUS);
	CHECK(two.begins == 1);
}

TEST_CASE("the refusal of a later game is told, and not the silence of an earlier one") {
	const World world;
	FakeGame silent(world, "main-0001");
	FakeGame other(world, "main-0002");
	for (FakeGame *hanging : { &silent, &other }) {
		FakeGame &refusing = hanging == &silent ? other : silent;
		Tools tools(world.options());
		hanging->hangs = true;
		refusing.refuse("This project has no budget.");
		CHECK(run(tools, "figures", KEEP).text == "bad_value: This project has no budget.");
		hanging->hangs = false;
		refusing.refuse("");
	}
}

TEST_CASE("a watch that begins in a game that runs already says how late it is") {
	const World world;
	FakeGame game(world, "main-0001");
	game.session.opened -= 30;
	REQUIRE(write_session(game.folder, game.session));
	Tools tools(world.options());
	const std::string kept = run(tools, "figures", KEEP).text;
	CHECK_MESSAGE(has(kept, "\nmain-0001: it runs there from now on. What came before is not known."), kept);
	const std::string status = run(tools, "session", STATUS).text;
	CHECK_MESSAGE((has(status, "1 broken of budget. The watch began 3") && has(status, " s after the start of the game. What came before is not known.")), status);
}

TEST_CASE("a verdict that nobody knows is never told as one") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools tools(world.options());
	const auto status = [&tools] { return run(tools, "session", STATUS).text; };
	run(tools, "figures", KEEP);
	game.knows_runs = false;
	CHECK(has(status(), "\n  Not known: the addon of this game is older than this server."));
	game.state = "not_answering";
	game.is_silent = true;
	CHECK(has(status(), "\n  Not known now: the main thread does not answer. Kept watch"));
	game.state = "running";
	game.is_silent = false;
	game.knows_runs = true;
	const std::string client = game.client_of("budget");
	REQUIRE_FALSE(client.empty());
	// The game forgot it, and gets it again.
	{
		const std::lock_guard lock(game.watches_mutex);
		game.watches.clear();
	}
	CHECK(has(status(), "Not known: the game has lost this watch."));
	const Session ended_now = [&] {
		Session session = game.session;
		session.ended = now_s();
		return session;
	}();
	REQUIRE(write_session(game.folder, ended_now));
	CHECK(has(status(), "\n  Not known: the game had lost this watch. Kept watch"));
	const auto ended = [&](std::vector<RunVerdict> verdicts) {
		Session session = game.session;
		session.verdicts = std::move(verdicts);
		REQUIRE(end_session(game.folder, session, now_s()));
		return status();
	};
	CHECK(has(ended({ { client, "budget", "2 broken of Hello." } }), "\n  2 broken of Hello. The watch began "));
	// Those of another agent and of another watch are not this one.
	const std::string text = ended({ { "other", "budget", "3 broken." }, { client, "low", "4 broken." } });
	CHECK_FALSE(has(text, "broken"));
}

TEST_CASE("stop asks a game for its verdict before the end by force") {
	const World world;
	OwnGame own(world);
	own.come_to_first_frame();
	const std::string stopped = run(own.tools, "session", R"({"action":"stop"})").text;
	CHECK_MESSAGE((has(stopped, "was ended by force") && has(stopped, "\n  Before it was asked to quit: 1 broken of budget. What came after that is not known. Kept watch")), stopped);
	CHECK(has(run(own.tools, "session", STATUS).text, "\n  Before it was asked to quit: 1 broken of budget."));
}

TEST_CASE("stop waits for the verdict no longer than a second") {
	const World world;
	OwnGame own(world);
	own.come_to_first_frame();
	const int asked = own.game->status_calls;
	own.game->state_ms = 1'500;
	const auto began = std::chrono::steady_clock::now();
	const std::string stopped = run(own.tools, "session", R"({"action":"stop"})").text;
	CHECK_MESSAGE(has(stopped, "\n  Not known: the game did not answer before its end. Kept watch"), stopped);
	CHECK(std::chrono::steady_clock::now() - began >= std::chrono::milliseconds(KeptWatches::VERDICT_MS));
	CHECK(own.game->status_calls == asked + 1);
}

TEST_CASE("stop says why a game that answered has no verdict") {
	const World world;
	OwnGame own(world);
	own.come_to_first_frame();
	own.game->knows_runs = false;
	const std::string stopped = run(own.tools, "session", R"({"action":"stop"})").text;
	CHECK_MESSAGE(has(stopped, "\n  Not known: the addon of this game is older than this server. Kept watch"), stopped);
}

TEST_CASE("a game that does not answer is not asked for the end of each watch") {
	const World world;
	FakeGame game(world, "main-0001");
	Kept kept(std::chrono::milliseconds(300));
	for (const char *name : { "a", "b" }) {
		bool is_kept = false;
		kept.watches.keep(name, std::string(R"({"client":"agent","name":")") + name + "\"}", { game.session }, kept.interest, is_kept);
		REQUIRE(is_kept);
	}
	game.hangs = true;
	kept.watches.end("", kept.interest);
	CHECK(game.ends == 1);
	std::this_thread::sleep_for(std::chrono::milliseconds(350));
	kept.watches.begin_in({ game.session }, kept.interest);
	kept.watches.begin_in({ game.session }, kept.interest);
	CHECK(game.ends == 2);
}

TEST_CASE("the verdict before a stop that failed is not that of the whole run") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools::Options options = world.options();
	options.quit_ms = 50;
	options.allows_hold = true;
	Tools tools(std::move(options));
	run(tools, "figures", KEEP);
	CHECK(run(tools, "session", R"({"action":"stop"})").is_error);
	REQUIRE(end_session(game.folder, game.session, now_s()));
	CHECK(has(run(tools, "session", STATUS).text, "\n  Not known: the game ended without its verdict. Kept watch"));
}

TEST_CASE("a game that loads gets a watch for each run at its first frame, and is not asked before it") {
	const World world;
	OwnGame own(world);
	const std::string loads = run(own.tools, "session", R"({"action":"status","wait_s":1})").text;
	CHECK_MESSAGE(has(loads, "\n  The watch budget has not begun in this game yet."), loads);
	CHECK(own.game->begins == 0);
	own.come_to_first_frame();
	CHECK(own.game->begins == 1);
}

TEST_CASE("a game that loads as the agent gives a watch gets it at its first frame") {
	const World world;
	OwnGame own(world);
	run(own.tools, "figures", R"({"action":"unwatch"})");
	const std::string kept = run(own.tools, "figures", KEEP).text;
	CHECK_MESSAGE(has(kept, " A game that loads now gets it at its first frame."), kept);
	CHECK(own.game->begins == 0);
	own.come_to_first_frame();
	CHECK(own.game->begins == 1);
}

TEST_CASE("a first frame waits for the order of the agent, and asks again at once") {
	const World world;
	FakeGame one(world, "main-0001");
	FakeGame two(world, "main-0002");
	two.hangs = true;
	std::atomic<bool> may_answer{ false };
	one.on_begin = [&] { CHECK(comes_true([&] { return may_answer.load(); })); };
	Kept kept;
	std::thread keeping([&] { CHECK(kept.keep({ one.session })); });
	REQUIRE(comes_true([&] { return one.begins == 1; }));
	std::thread first_frame([&] { kept.watches.begin_at_first_frame(two.session, kept.interest); });
	std::this_thread::sleep_for(std::chrono::milliseconds(200));
	may_answer = true;
	keeping.join();
	first_frame.join();
	CHECK(two.begins == 1);
	two.hangs = false;
	kept.watches.begin_at_first_frame(two.session, kept.interest);
	CHECK_FALSE(two.client_of("budget").empty());
}

TEST_CASE("unwatch for one game does not end a watch for every game") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools tools(world.options());
	run(tools, "figures", KEEP);
	CHECK(run(tools, "figures", R"({"action":"unwatch","game":"main-0001"})").text.starts_with("bad_value: You have watches with `each_run`"));
	CHECK(run(tools, "figures", R"({"action":"unwatch","name":"budget","game":"main-0001"})").text.starts_with("bad_value: The watch budget is for every game"));
	CHECK_FALSE(game.client_of("budget").empty());
	CHECK(has(run(tools, "session", STATUS).text, "Kept watch"));
}

TEST_CASE("no more watches are kept than a game takes") {
	const World world;
	Tools tools(world.options());
	const auto keep = [&tools](std::size_t number) { return run(tools, "figures", R"({"action":"watch","on":"budget","each_run":true,"name":"w)" + std::to_string(number) + "\"}"); };
	const std::int64_t usual = WatchLimits()[WatchLimit::WATCHES];
	for (std::int64_t number = 0; number < usual; ++number) {
		CHECK_FALSE(keep(static_cast<std::size_t>(number)).is_error);
	}
	CHECK(has(keep(static_cast<std::size_t>(usual)).text, std::to_string(usual) + " watches are kept"));
	CHECK_FALSE(keep(0).is_error);
}

TEST_CASE("a status that waits begins the watches before its wait") {
	const World world;
	Tools tools(world.options());
	run(tools, "figures", KEEP);
	FakeGame game(world, "main-0001");
	CHECK(has(run(tools, "session", R"({"action":"status","wait_s":1})").text, "1 broken of budget."));
	CHECK_FALSE(game.is_asked_first);
}

TEST_CASE("an answer that is older than the watch does not call it lost") {
	const World world;
	const FakeGame game(world, "main-0001");
	Kept kept;
	REQUIRE(kept.keep());
	const KeptQuestion question = kept.watches.question();
	const GameReply answer = Kept::ask(game, question);
	kept.watches.begin_in({ game.session }, kept.interest);
	CHECK(has(kept.watches.lines(game.session, question, answer), "Not known yet: the watch began just now."));
	kept.watches.begin_in({ game.session }, kept.interest);
	CHECK(has(kept.lines(game), "1 broken of budget."));
	CHECK(game.begins == 1);
}

TEST_CASE("a watch that a game did not end is told, and ends there with a later call") {
	const World world;
	FakeGame game(world, "main-0001");
	Kept kept(std::chrono::milliseconds(0));
	REQUIRE(kept.keep({ game.session }));
	game.hangs = true;
	const KeptWatches::Ended ended = kept.watches.end("budget", kept.interest);
	CHECK(ended.count == 0);
	CHECK(ended.silent == std::vector<std::string>{ "main-0001" });
	CHECK(kept.watches.still_ends("main-0001", "budget"));
	CHECK(has(kept.lines(game), "An ended watch budget may still run here"));
	game.hangs = false;
	kept.watches.begin_in({ game.session }, kept.interest);
	CHECK(game.client_of("budget").empty());
	CHECK_FALSE(kept.watches.still_ends("main-0001", "budget"));
	CHECK(kept.lines(game).empty());
}

TEST_CASE("unwatch names the games that did not answer, and a watch cannot take the name there") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools tools(world.options());
	run(tools, "figures", KEEP);
	game.hangs = true;
	const std::string text = run(tools, "figures", R"({"action":"unwatch","name":"budget"})").text;
	CHECK_MESSAGE(has(text, "0 watches ended in the games that run. main-0001 did not answer"), text);
	game.hangs = false;
	const std::string plain = R"({"action":"watch","name":"budget","when":"fps < 9"})";
	CHECK(run(tools, "figures", plain).text.starts_with("not_answering: The kept watch budget is over"));
	CHECK_FALSE(run(tools, "figures", R"({"action":"unwatch","name":"budget","game":"main-0001"})").is_error);
	CHECK_FALSE(has(run(tools, "session", STATUS).text, "may still run here"));
	CHECK_FALSE(run(tools, "figures", plain).is_error);
}

TEST_CASE("an earlier watch ends in a game that refuses the new one, and its verdict is not that of the new one") {
	const World world;
	FakeGame one(world, "main-0001");
	FakeGame two(world, "main-0002");
	Kept kept;
	REQUIRE(kept.keep({ one.session, two.session }));
	two.refuse("No figure has this name.");
	REQUIRE(kept.keep({ one.session, two.session }));
	CHECK_FALSE(one.client_of("budget").empty());
	CHECK(two.client_of("budget").empty());
	CHECK(has(kept.lines(two), "did not begin in this game: No figure has this name."));
	Session ended = two.session;
	ended.verdicts = { { AGENT, "budget", "9 held." } };
	CHECK(has(kept.watches.ended_lines(ended), "did not begin in this game: No figure has this name."));
}

TEST_CASE("the games are asked for a watch at once, and not one after another") {
	const World world;
	FakeGame one(world, "main-0001");
	FakeGame two(world, "main-0002");
	// Each answers only when the other is asked too.
	one.on_begin = two.on_begin = [&] { CHECK(comes_true([&] { return one.begins == 1 && two.begins == 1; })); };
	Kept kept;
	REQUIRE(kept.keep());
	kept.watches.begin_in({ one.session, two.session }, kept.interest);
	CHECK(has(kept.lines(one), "1 broken of budget."));
	CHECK(has(kept.lines(two), "1 broken of budget."));
}

TEST_CASE("calls at the same time begin a watch once") {
	const World world;
	FakeGame game(world, "main-0001");
	Kept kept;
	REQUIRE(kept.keep());
	GameReply problem;
	const std::shared_ptr<HeldLinks::Held> held = kept.links.hold(game.session, problem);
	REQUIRE(held != nullptr);
	std::unique_lock asks(held->mutex);
	const auto begin = [&] { kept.watches.begin_in({ game.session }, kept.interest); };
	std::thread first(begin);
	std::thread second(begin);
	// Both look what is due and wait for the connection.
	std::this_thread::sleep_for(std::chrono::milliseconds(200));
	asks.unlock();
	first.join();
	second.join();
	CHECK(game.begins == 1);
}

TEST_CASE("a watch that the agent replaces does not come back through a call at the same time") {
	const World world;
	FakeGame one(world, "main-0001");
	FakeGame two(world, "main-0002");
	Kept kept;
	REQUIRE(kept.keep());
	std::atomic<bool> may_answer{ false };
	two.on_begin = [&] { CHECK(comes_true([&] { return may_answer.load(); })); };
	std::thread replacing([&] { CHECK(kept.keep({ one.session, two.session })); });
	REQUIRE(comes_true([&] { return !one.client_of("budget").empty() && two.begins == 1; }));
	std::thread finding([&] { kept.watches.begin_in({ one.session }, kept.interest); });
	std::this_thread::sleep_for(std::chrono::milliseconds(200));
	may_answer = true;
	finding.join();
	replacing.join();
	CHECK(one.begins == 1);
}
