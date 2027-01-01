// Pins that a running game gets its own values back. The regressions each catches: two changes of one place put back in
// the order they came (so the first change stays), a value of the game overwritten by an older one, a place that is gone
// written again, and a value that a setter rounded taken for one that the game wrote.
#include <doctest/doctest.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "core/logic/change_journal.h"

using namespace gubbins::logic;

namespace {

using Game = std::map<std::string, int>;

/// A value of `game`, whose setter takes no more than 100.
class Place : public ChangePlace<int> {
public:
	Place(Game &game, std::string name) : game_(game), name_(std::move(name)) {}
	std::string name() const override { return name_; }
	std::optional<int> read() const override {
		const auto found = game_.find(name_);
		return found == game_.end() ? std::nullopt : std::optional<int>(found->second);
	}
	void write(const int &value) override { game_.at(name_) = value > 100 ? 100 : value; }

private:
	Game &game_;
	std::string name_;
};

} // namespace

TEST_CASE("every place has the value of the game again, also one that was changed twice") {
	Game game{ { "fog", 1 }, { "glow", 2 } };
	const Game before = game;
	ChangeJournal<int> journal;
	journal.add(std::make_unique<Place>(game, "fog"), 5);
	journal.add(std::make_unique<Place>(game, "glow"), 6);
	journal.add(std::make_unique<Place>(game, "fog"), 7);
	for (int turn = 0; turn < 3; ++turn) {
		journal.give();
		CHECK(game == Game{ { "fog", 7 }, { "glow", 6 } });
		for (const auto &taken : journal.take_back()) {
			CHECK(taken.end == ChangeEnd::BACK);
		}
		CHECK(game == before);
	}
	CHECK(journal.take_back().empty());
}

TEST_CASE("a value that the game wrote in the meantime stays, and is the one that the next turn gives back") {
	Game game{ { "fog", 1 } };
	ChangeJournal<int> journal;
	journal.add(std::make_unique<Place>(game, "fog"), 5);
	journal.give();
	game["fog"] = 3;
	CHECK(journal.take_back().front().end == ChangeEnd::KEPT);
	CHECK(game["fog"] == 3);
	journal.give();
	CHECK(journal.take_back().front().end == ChangeEnd::BACK);
	CHECK(game["fog"] == 3);
}

TEST_CASE("a place that is gone is told and not written") {
	Game game{ { "fog", 1 }, { "glow", 2 } };
	ChangeJournal<int> journal;
	journal.add(std::make_unique<Place>(game, "fog"), 5);
	journal.add(std::make_unique<Place>(game, "glow"), 6);
	journal.give();
	game.erase("fog");
	const auto taken = journal.take_back();
	REQUIRE(taken.size() == 2);
	CHECK(taken[0].end == ChangeEnd::BACK);
	CHECK(taken[1].change == 0);
	CHECK(taken[1].end == ChangeEnd::GONE);
	CHECK(game == Game{ { "glow", 2 } });
}

TEST_CASE("a value that the setter of the game limits is put back as any other") {
	Game game{ { "fog", 1 } };
	ChangeJournal<int> journal;
	journal.add(std::make_unique<Place>(game, "fog"), 500);
	journal.give();
	CHECK(journal.changes().front().given == 100);
	CHECK(journal.take_back().front().end == ChangeEnd::BACK);
	CHECK(game["fog"] == 1);
}

TEST_CASE("a change that is renewed holds against a game that writes each frame, which gets its last value back") {
	Game game{ { "fog", 1 } };
	ChangeJournal<int> journal;
	journal.add(std::make_unique<Place>(game, "fog"), 5);
	journal.give();
	for (int frame = 2; frame < 5; ++frame) {
		game["fog"] = frame;
		journal.renew();
		CHECK(game["fog"] == 5);
	}
	CHECK(journal.take_back().front().end == ChangeEnd::BACK);
	CHECK(game["fog"] == 4);
}
