// Pins that a running game gets its own values back. The regressions each catches: two changes of one place put back in
// the order they came (so the first change stays), a value of the game overwritten by an older one, a place that is gone
// written again, a value that a setter rounded taken for one that the game wrote, a value told as back that a setter of the
// game did not take, and a change that another one altered without a word.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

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
		for (const ChangeEnd end : journal.take_back()) {
			CHECK(end == ChangeEnd::BACK);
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
	CHECK(journal.take_back().front() == ChangeEnd::KEPT);
	CHECK(game["fog"] == 3);
	journal.give();
	CHECK(journal.take_back().front() == ChangeEnd::BACK);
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
	CHECK(taken[0] == ChangeEnd::GONE);
	CHECK(taken[1] == ChangeEnd::BACK);
	CHECK(game == Game{ { "glow", 2 } });
}

TEST_CASE("a value that the setter of the game limits is put back as any other") {
	Game game{ { "fog", 1 } };
	ChangeJournal<int> journal;
	journal.add(std::make_unique<Place>(game, "fog"), 500);
	journal.give();
	CHECK(journal.changes().front().given == 100);
	CHECK(journal.take_back().front() == ChangeEnd::BACK);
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
	CHECK(journal.take_back().front() == ChangeEnd::BACK);
	CHECK(game["fog"] == 4);
}

TEST_CASE("a change whose value a later one alters is told, and both go back") {
	Game game{ { "fog", 1 } };
	ChangeJournal<int> journal;
	journal.add(std::make_unique<Place>(game, "fog"), 5);
	CHECK_FALSE(journal.give().has_value());
	journal.take_back();
	journal.add(std::make_unique<Place>(game, "fog"), 7);
	CHECK(journal.give() == std::optional<std::size_t>(0));
	journal.take_back();
	CHECK(game["fog"] == 1);
}

namespace {

/// `health`, which the game keeps at `most` or less, and `most`, whose setter cuts `health`.
class LimitedPlace : public Place {
public:
	LimitedPlace(Game &game, std::string name) : Place(game, std::move(name)), all_(game) {}
	void write(const int &value) override {
		Place::write(value);
		all_["health"] = std::min(all_["health"], all_["most"]);
	}

private:
	Game &all_;
};

/// A value that only falls.
class FallingPlace : public Place {
public:
	FallingPlace(Game &game, std::string name) : Place(game, std::move(name)) {}
	void write(const int &value) override {
		if (value < *read()) {
			Place::write(value);
		}
	}
};

/// A value that the game has no use for any more.
class UnusedPlace : public Place {
public:
	using Place::Place;
	bool is_in_use() const override { return false; }
};

} // namespace

TEST_CASE("a value that the setter of another change cut is whole again at the end") {
	const Game before{ { "health", 90 }, { "most", 100 } };
	for (const bool limit_first : { true, false }) {
		CAPTURE(limit_first);
		Game game = before;
		ChangeJournal<int> journal;
		journal.add(std::make_unique<LimitedPlace>(game, limit_first ? "most" : "health"), limit_first ? 50 : 30);
		journal.add(std::make_unique<LimitedPlace>(game, limit_first ? "health" : "most"), limit_first ? 30 : 50);
		CHECK_FALSE(journal.give().has_value());
		CHECK(game == Game{ { "health", 30 }, { "most", 50 } });
		CHECK(journal.take_back() == std::vector{ ChangeEnd::BACK, ChangeEnd::BACK });
		CHECK(game == before);
	}
}

TEST_CASE("a place that does not take its own value again, or that the game does not use, is no good end") {
	Game game{ { "fog", 5 }, { "glow", 5 } };
	ChangeJournal<int> journal;
	journal.add(std::make_unique<FallingPlace>(game, "fog"), 2);
	journal.add(std::make_unique<UnusedPlace>(game, "glow"), 2);
	journal.give();
	CHECK(journal.take_back() == std::vector{ ChangeEnd::REFUSED, ChangeEnd::UNUSED });
	CHECK(game == Game{ { "fog", 2 }, { "glow", 5 } });
}

TEST_CASE("a change that is left out is neither given nor taken back, and the others are") {
	Game game{ { "fog", 5 }, { "glow", 5 } };
	ChangeJournal<int> failed;
	failed.add(std::make_unique<Place>(game, "glow"), 0);
	ChangeJournal<int> all;
	all.add(std::make_unique<Place>(game, "glow"), 0);
	all.add(std::make_unique<Place>(game, "fog"), 0);
	all.leave_out(failed);
	all.give();
	CHECK(game == Game{ { "fog", 0 }, { "glow", 5 } });
	CHECK(all.take_back() == std::vector{ ChangeEnd::BACK });
	CHECK(game == Game{ { "fog", 5 }, { "glow", 5 } });
}
