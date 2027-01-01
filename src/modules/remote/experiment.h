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

#include "core/agent_link.h"
#include "core/gubbins_sampler.h"
#include "core/logic/change_journal.h"
#include "core/logic/turn_meter.h"
#include "core/logic/turn_pace.h"
#include "core/main_loop_hooks.h"
#include "modules/remote/change_notice.h"
#include "modules/remote/change_places.h"
#include "modules/remote/experiment_guard.h"
#include "modules/remote/frame_drawer.h"
#include "modules/remote/logic/change_time.h"
#include "modules/remote/logic/experiment_texts.h"
#include "modules/remote/other_load.h"
#include "modules/remote/still_cover.h"

namespace godot {
class SceneTree;
} // namespace godot

namespace gubbins::remote {

/// The one change of the running game that an agent makes for a while: it gives the values, measures them in turns with
/// the game's own where it is asked to, and puts all back. It ends by its time, by the agent, by the person, and with
/// the agent's last connection. While there is none it holds nothing and no frame calls it. All of it is the main
/// thread's, and its time is the real clock's.
class Experiment : public AgentLink::Holder {
public:
	/// Changes that the game gets together, as one state of the measurement.
	struct Candidate {
		std::string name;
		std::vector<std::pair<std::unique_ptr<VariantPlace>, godot::Variant>> changes;
		/// The frames until its time neither falls nor rises.
		std::size_t settle_frames = logic::TurnMeter::STILL_FRAMES;
		/// How an answer names its changes, for more than it can list. Empty: one line for each.
		std::string changes_line{};
	};
	struct Plan {
		/// Who began it, as the agent named itself in its `hello`.
		std::string client;
		/// More than one only for a measurement.
		std::vector<Candidate> candidates;
		bool measures = true;
		/// Each candidate turns an effect of the game off, so the result is what the game pays for that effect. One that
		/// cannot be measured then ends only its own row.
		bool are_effects = false;
		/// The last candidate has the changes of all others together. It goes on without those of a candidate that cannot be
		/// measured.
		bool ends_with_all = false;
		/// The effects that are not measured, a line each.
		std::vector<std::string> left_out{};
		/// What the agent must know of the changes besides their values, a line each.
		std::vector<std::string> notes{};
		/// Pauses the game for the measurement, unless it is paused already.
		bool holds_still = false;
		/// Writes the values again before each draw, for a game that writes them itself in every frame.
		bool renews = false;
		/// How long the values stay, and the longest time of a measurement.
		ChangeTime time{};
	};

	static Experiment &shared();

	/// Begins it. Answers the reason where it cannot, and then nothing is changed.
	std::string begin(Plan plan);
	/// Puts all back and ends it, with the reason for the result.
	void end(std::string reason);
	/// An agent paused the game itself, so it stays paused after the measurement.
	void leave_paused() { holds_game_ = false; }
	/// Ends it where `client` began it, whose last connection closed.
	void forget(const std::string &client);

	/// Whether the game has values that are not its own, or gets them in turns.
	bool is_running() const { return told_.state == ExperimentState::KEEPS || told_.state == ExperimentState::MEASURES; }
	/// The one that runs, or else the last one, as `client` reads it.
	ExperimentTold told(const std::string &client) const;
	/// A line of the one that runs, or empty.
	std::string line() const;

	// What the panel shows.
	std::vector<std::string> held_lines() override;
	std::size_t held_count() const override { return is_running() ? 1 : 0; }
	void end_all() override { end("The person at the game ended it."); }

private:
	using Journal = logic::ChangeJournal<godot::Variant>;

	/// The end of each turn of the main loop. A measurement draws the frame there that the engine left out, as in a
	/// minimised window: where the engine's own draw would be, so that the frame's other parts keep their times.
	class TurnEnd : public TurnListener {
	public:
		explicit TurnEnd(Experiment &experiment) : experiment_(experiment) {}
		void turn_ended() override;

	private:
		Experiment &experiment_;
	};

	/// How many seconds the frames that the measurement still needs take at the pace of now.
	std::int64_t needed_for_frames_s() const;
	/// How many seconds are left: of its time, or as many as the measurement is expected to need at the pace of now.
	std::int64_t left_s() const;
	static void on_shared_frame();
	static void on_shared_draw();
	void on_frame();
	void measure();
	/// Gives the state `state` of the meter to the game. Answers false where the game wrote a value of the state before it.
	bool show(std::size_t state);
	/// Ends what the candidate `index` is measured for: its row, where each is an effect, or else the experiment. Answers
	/// whether the experiment goes on.
	bool give_up(std::size_t index, std::string reason);
	/// Gives the candidate `index`. Answers false where the game did not take a value, and then it is over.
	bool give(std::size_t index);
	/// Takes the given candidate back, if there is one, and keeps what became of it in `ends_`.
	void take_back();
	/// Adds a line to the result for each change of `journal` that is not simply back.
	void tell_ends(const Journal &journal, const std::vector<logic::ChangeEnd> &ends);
	/// Runs `work`, in which a setter of the game or its handler of a draw can end the experiment. That end waits until
	/// `work` is through, because `work` still uses what an end takes away.
	template <typename Work>
	void hold_end(Work &&work);
	void watch_frames(bool is_on);
	/// What only a measurement needs: its figures, frames at full speed, and the cover over what flickers.
	void begin_measuring(godot::SceneTree &tree);
	void end_measuring();
	static std::uint64_t compilations();

	Plan plan_;
	/// What it tells, but for the time that is left.
	ExperimentTold told_;
	/// One for each candidate.
	std::vector<Journal> journals_;
	/// By candidate: what became of each change as it was last taken back.
	std::vector<std::vector<logic::ChangeEnd>> ends_;
	std::optional<std::size_t> given_;
	/// How many works run that an end waits for, and its reason if one waits.
	std::int32_t holds_ = 0;
	std::optional<std::string> held_end_;
	std::optional<logic::TurnMeter> meter_;
	std::int64_t ends_usec_ = 0;
	logic::TurnPace turn_pace_;
	/// What the measurement holds: the sampler, and the time of the graphics card for the main view.
	godot::Ref<GubbinsSampler> sampler_;
	godot::RID viewport_;
	OtherLoad others_;
	/// How many candidates the last one goes on without.
	std::size_t without_ = 0;
	/// Whether the measurement paused the game.
	bool holds_game_ = false;
	Journal pace_;
	FrameDrawer drawer_;
	TurnEnd turn_end_{ *this };
	StillCover cover_;
	ChangeNotice notice_;
	GubbinsExperimentGuard::Pair guards_;
	godot::ObjectID tree_id_;
};

} // namespace gubbins::remote
