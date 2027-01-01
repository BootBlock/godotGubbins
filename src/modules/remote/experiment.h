#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/variant/rid.hpp>

#include "core/gubbins_sampler.h"
#include "core/logic/change_journal.h"
#include "core/logic/turn_meter.h"
#include "modules/remote/change_places.h"

namespace gubbins::remote {

/// The one change of the running game that an agent makes for a while: it gives the values, measures them in turns with
/// the game's own where it is asked to, and puts all back. It ends by its time, by the agent, by the person, and with
/// the agent's last connection. While there is none it holds nothing and no frame calls it. All of it is the main
/// thread's, and its time is the real clock's.
class Experiment {
public:
	static constexpr std::int64_t MOST_KEPT_S = 300;

	/// The figures of a measurement, in the order of `Result::costs`.
	enum class Figure : std::uint8_t { GRAPHICS_CARD, MAIN_THREAD, COUNT };
	static constexpr auto FIGURES = static_cast<std::size_t>(Figure::COUNT);

	/// Changes that the game gets together, as one state of the measurement.
	struct Candidate {
		std::string name;
		std::vector<std::pair<std::unique_ptr<VariantPlace>, godot::Variant>> changes;
		/// The frames until its time neither falls nor rises.
		std::size_t settle_frames = logic::TurnMeter::STILL_FRAMES;
	};
	struct Plan {
		/// Who began it, as the agent named itself in its `hello`.
		std::string client;
		/// More than one only for a measurement.
		std::vector<Candidate> candidates;
		bool measures = true;
		/// Writes the values again before each draw, for a game that writes them itself in every frame.
		bool renews = false;
		std::int64_t keep_s = 30;
	};
	enum class State : std::uint8_t { NONE, KEEPS, MEASURES, ENDED };
	struct Result {
		std::vector<std::string> names;
		/// By candidate, by figure. Empty without a measurement that came to its end.
		std::vector<std::vector<logic::TurnCost>> costs;
		/// Why it ended early, or empty.
		std::string problem;
		/// What did not go back to the value that the game had, a line each.
		std::vector<std::string> not_back;
	};

	static Experiment &shared();

	/// Begins it. Answers the reason where it cannot, and then nothing is changed.
	std::string begin(Plan plan);
	/// Puts all back and ends it, with the reason for the result.
	void end(std::string reason);
	/// Ends it where `client` began it, whose last connection closed.
	void forget(const std::string &client);

	State state() const { return state_; }
	/// Whether the game has values that are not its own, or gets them in turns.
	bool is_running() const { return state_ == State::KEEPS || state_ == State::MEASURES; }
	const std::string &client() const { return plan_.client; }
	/// How many seconds are left: of its time, or as many as the measurement is expected to need at the pace of now.
	std::int64_t left_s() const;
	/// Of the last one that ended.
	const Result &result() const { return result_; }

private:
	using Journal = logic::ChangeJournal<godot::Variant>;

	static void on_shared_frame();
	static void on_shared_draw();
	void on_frame();
	void measure();
	/// Gives the state `state` of the meter to the game. Answers false where the game wrote a value of the state before it.
	bool show(std::size_t state);
	/// Takes the given candidate back. Answers the place that the game wrote itself, or empty.
	std::string take_back(bool tells);
	void watch_frames(bool is_on);
	void hold_figures(bool is_held);
	static std::uint64_t compilations();

	Plan plan_;
	State state_ = State::NONE;
	Result result_;
	/// One for each candidate.
	std::vector<Journal> journals_;
	std::optional<std::size_t> given_;
	std::optional<logic::TurnMeter> meter_;
	std::int64_t ends_usec_ = 0;
	/// What the measurement holds: the sampler, and the time of the graphics card for the main view.
	godot::Ref<GubbinsSampler> sampler_;
	godot::RID viewport_;
	godot::ObjectID tree_id_;
};

} // namespace gubbins::remote
