#include "modules/remote/live_watches.h"

#include <algorithm>
#include <chrono>
#include <iterator>
#include <limits>
#include <utility>

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/project_setting.h"
#include "core/running_tree.h"
#include "core/text.h"
#include "modules/remote/budget_choice.h"
#include "modules/remote/headset.h"

namespace gubbins::remote {

namespace {

using Clock = std::chrono::steady_clock;

const char *const SIGNAL_PROCESS = "process_frame";
constexpr std::size_t KIB = 1'024;
/// How long a reading waits for the one who began it.
constexpr std::int64_t FETCH_USEC = 15'000'000;

std::int64_t now_usec() {
	return static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec());
}

std::string kib_text(std::size_t bytes) {
	return std::to_string((bytes + KIB - 1) / KIB) + " KiB";
}

/// Whether `name` asks for the watch. No name asks for each.
bool is_named(const LiveWatch &watch, const std::string &name) {
	return name.empty() || watch.plan().name == name;
}

/// Starts with the highest values that the project allows.
WatchLimits limits_of_project() {
	WatchLimits limits;
	for (std::size_t index = 0; index < WatchLimits::RANGES.size(); ++index) {
		const auto limit = static_cast<WatchLimit>(index);
		const WatchLimits::Range &range = WatchLimits::range(limit);
		limits.set_ceiling(limit, read_setting<std::int64_t>(range.setting, range.highest));
	}
	return limits;
}

} // namespace

std::size_t LiveWatches::Board::running() const {
	return static_cast<std::size_t>(std::count_if(watches.begin(), watches.end(), [](const auto &watch) { return watch->runs(); }));
}

std::size_t LiveWatches::Board::ring_bytes() const {
	std::size_t sum = 0;
	for (const std::unique_ptr<LiveWatch> &watch : watches) {
		sum += watch->ring_bytes();
	}
	return sum;
}

template <typename Work>
void LiveWatches::for_each_running(Work &&work) {
	for (auto &[client, board] : boards_) {
		for (const std::unique_ptr<LiveWatch> &watch : board.watches) {
			if (watch->runs()) {
				work(board, *watch);
			}
		}
	}
}

LiveWatches &LiveWatches::shared() {
	static LiveWatches watches;
	return watches;
}

void LiveWatches::declare_settings() {
	for (const WatchLimits::Range &range : WatchLimits::RANGES) {
		declare_setting(range.setting, range.highest, false, godot::PROPERTY_HINT_RANGE, string_of(std::to_string(range.lowest) + "," + std::to_string(range.highest)));
	}
}

LiveWatches::Board &LiveWatches::board_of(const std::string &client) {
	const auto [place, is_new] = boards_.try_emplace(client);
	Board &board = place->second;
	if (is_new) {
		board.limits = limits_of_project();
		share_memory(board);
	}
	return board;
}

std::int64_t LiveWatches::memory_of_others(const std::string &client) const {
	std::int64_t sum = 0;
	for (const auto &[name, board] : boards_) {
		sum += name == client || board.watches.empty() ? 0 : board.limits[WatchLimit::MEMORY_KIB];
	}
	return sum;
}

void LiveWatches::share_memory(Board &board) {
	const std::size_t whole = static_cast<std::size_t>(board.limits[WatchLimit::MEMORY_KIB]) * KIB;
	board.events.set_limits({ board.limits[WatchLimit::MINUTE_EVENTS], whole - std::min(whole, board.ring_bytes()),
			static_cast<std::size_t>(board.limits[WatchLimit::PICTURE_KIB]) * KIB });
}

std::string LiveWatches::begin(const std::string &client, WatchPlan plan) {
	if (plan.on == WatchOn::BUDGET) {
		if (std::string problem = choose_budgets(plan); !problem.empty()) {
			return problem;
		}
	}
	Board &board = board_of(client);
	const auto old = std::find_if(board.watches.begin(), board.watches.end(), [&](const auto &watch) { return watch->runs() && watch->plan().name == plan.name; });
	const std::size_t replaced = old == board.watches.end() ? 0 : 1;
	const auto most = static_cast<std::size_t>(board.limits[WatchLimit::WATCHES]);
	if (board.running() - replaced >= most) {
		return std::to_string(most) + " watches run, which is the limit `watches`. End one with `unwatch`, or set a higher limit.";
	}
	const std::size_t all = held_count();
	if (all - replaced >= MOST_WATCHES) {
		return std::to_string(all) + " watches of several agents run on this game, and no more are possible. Try again when one ends.";
	}
	const std::int64_t others = memory_of_others(client);
	if (others + board.limits[WatchLimit::MEMORY_KIB] > MOST_MEMORY_KIB) {
		return "The watches of other agents may use " + std::to_string(others) + " KiB of the " + std::to_string(MOST_MEMORY_KIB) + " KiB for all. Set a lower `memory_kib`.";
	}
	// Its ring, and room for one record of the same size.
	const std::size_t needed = plan.columns.empty() ? 0 : 2 * WatchRing::bytes_of(plan.columns.size());
	const std::size_t taken = board.ring_bytes() - (replaced == 0 ? 0 : (*old)->ring_bytes());
	const std::size_t whole = static_cast<std::size_t>(board.limits[WatchLimit::MEMORY_KIB]) * KIB;
	if (taken + needed > whole) {
		return "This watch needs " + kib_text(needed) + " for its rows and one record. " + kib_text(taken) + " of " + kib_text(whole) +
				" are taken. Use fewer figures, end a watch, or set a higher `memory_kib`.";
	}
	std::string problem;
	std::unique_ptr<LiveWatch> watch = LiveWatch::make(last_watch_ + 1, std::move(plan), figures_, long_frames_, marks_, problem);
	if (watch == nullptr) {
		figures_.apply();
		return problem;
	}
	++last_watch_;
	if (replaced != 0) {
		finish(board, **old, WatchEnd::REPLACED, now_usec());
	}
	if (watch->plan().on == WatchOn::LOG) {
		log_.add(watch->id(), watch->plan().match, watch->plan().least);
	}
	board.events.add_watch(watch->id(), watch->higher_is_worse());
	board.watches.push_back(std::move(watch));
	if (board.watches.size() - board.running() > MOST_ENDED) {
		const auto has_no_news = [&board](const auto &one) { return !one->runs() && board.events.tally(one->id()).changed <= one->told(); };
		auto oldest = std::find_if(board.watches.begin(), board.watches.end(), has_no_news);
		if (oldest == board.watches.end()) {
			oldest = std::find_if(board.watches.begin(), board.watches.end(), [](const auto &one) { return !one->runs(); });
		}
		board.events.forget_watch((*oldest)->id());
		board.watches.erase(oldest);
	}
	share_memory(board);
	figures_.apply();
	update_hold();
	return {};
}

void LiveWatches::let_go(const std::vector<std::uint32_t> &slots) {
	for (const std::uint32_t slot : slots) {
		figures_.let_go(slot);
	}
	figures_.apply();
}

void LiveWatches::finish(Board &board, LiveWatch &watch, WatchEnd end, std::int64_t now) {
	const std::vector<std::uint32_t> slots = watch.slots();
	watch.finish(end, now, board.events);
	log_.remove(watch.id());
	let_go(slots);
	share_memory(board);
}

std::size_t LiveWatches::end(const std::string &client, const std::string &name) {
	const auto board = boards_.find(client);
	std::size_t ended = 0;
	if (board != boards_.end()) {
		for (const std::unique_ptr<LiveWatch> &watch : board->second.watches) {
			if (watch->runs() && is_named(*watch, name)) {
				finish(board->second, *watch, WatchEnd::BY_AGENT, now_usec());
				++ended;
			}
		}
	}
	update_hold();
	return ended;
}

std::string LiveWatches::set_limits(const std::string &client, const std::vector<std::pair<WatchLimit, std::int64_t>> &wanted) {
	Board &board = board_of(client);
	WatchLimits limits = board.limits;
	for (const auto &[limit, value] : wanted) {
		if (std::string problem = limits.set(limit, value); !problem.empty()) {
			return problem;
		}
	}
	if (const std::size_t rings = board.ring_bytes(); static_cast<std::size_t>(limits[WatchLimit::MEMORY_KIB]) * KIB < rings) {
		return "The rows of your watches take " + kib_text(rings) + ". End a watch before you set a lower `memory_kib`.";
	}
	if (memory_of_others(client) + limits[WatchLimit::MEMORY_KIB] > MOST_MEMORY_KIB) {
		return "All agents together can use " + std::to_string(MOST_MEMORY_KIB) + " KiB, and the others have " + std::to_string(memory_of_others(client)) + " KiB.";
	}
	board.limits = limits;
	share_memory(board);
	return {};
}

bool LiveWatches::has_news(const std::string &client, const std::string &name) const {
	const auto found = boards_.find(client);
	return found != boards_.end() && std::any_of(found->second.watches.begin(), found->second.watches.end(), [&](const auto &watch) {
		return is_named(*watch, name) && (watch->has_end_news() || found->second.events.tally(watch->id()).changed > watch->told());
	});
}

bool LiveWatches::has_running(const std::string &client, const std::string &name) const {
	const auto board = boards_.find(client);
	return board != boards_.end() && std::any_of(board->second.watches.begin(), board->second.watches.end(), [&name](const auto &watch) { return watch->runs() && is_named(*watch, name); });
}

std::string LiveWatches::key_of(const std::string &client, const std::string &name) const {
	const auto board = boards_.find(client);
	for (std::size_t index = 0; board != boards_.end() && index < board->second.watches.size(); ++index) {
		const LiveWatch &watch = *board->second.watches[index];
		if (watch.runs() && watch.plan().name == name && watch.key().has_value()) {
			return watch.key()->name;
		}
	}
	return {};
}

WatchTold LiveWatches::described(const LiveWatch &watch, const Board &board, std::int64_t now) const {
	WatchTold told;
	told.id = watch.id();
	told.name = watch.plan().name;
	told.on = watch.plan().on;
	told.when = watch.plan().when;
	told.key = watch.key().has_value() ? watch.key()->name : std::string();
	told.columns = watch.columns();
	told.worst_column = watch.plan().worst_column;
	told.reads_each_frame = watch.plan().reads_each_frame();
	told.is_whole_run = watch.plan().is_whole_run;
	told.end = watch.end();
	told.began_usec = watch.began_usec();
	told.ended_usec = watch.ended_usec();
	told.records_long_frames = watch.records_long_frames();
	told.long_frames_since_usec = watch.long_frames_since_usec();
	told.left_s = watch.left_s(now);
	told.cost_us = watch.cost_us();
	told.tally = board.events.tally(watch.id());
	told.gone = watch.gone(now);
	told.unknown = watch.unknown();
	told.budgets = watch.budgets();
	return told;
}

BoardTold LiveWatches::told(const std::string &client, const std::string &name, std::int64_t number, bool marks) {
	Board &board = board_of(client);
	BoardTold told;
	told.now_usec = now_usec();
	told.limits = board.limits;
	std::vector<std::int64_t> wanted{ number };
	for (const std::unique_ptr<LiveWatch> &watch : board.watches) {
		if (!is_named(*watch, name)) {
			continue;
		}
		told.watches.push_back(described(*watch, board, told.now_usec));
		// Who asks for one event does not see the end of a watch.
		told.watches.back().is_end_new = number == 0 && marks && watch->take_end_news();
		const WatchTally &tally = told.watches.back().tally;
		wanted.insert(wanted.end(), { tally.first, tally.worst, tally.last });
	}
	const auto is_fresh = [&](const WatchEvent &event) {
		return std::any_of(board.watches.begin(), board.watches.end(), [&](const auto &watch) { return watch->id() == event.watch && is_named(*watch, name) && event.change > watch->told(); });
	};
	if (number == 0) {
		const auto most = static_cast<std::size_t>(board.limits[WatchLimit::ANSWER_EVENTS]);
		for (auto event = board.events.kept().rbegin(); event != board.events.kept().rend(); ++event) {
			if (!is_fresh(*event)) {
				continue;
			}
			if (told.fresh.size() < most) {
				told.fresh.insert(told.fresh.begin(), event->number);
			} else {
				++told.more_fresh;
			}
		}
		wanted.insert(wanted.end(), told.fresh.begin(), told.fresh.end());
		for (const std::unique_ptr<LiveWatch> &watch : board.watches) {
			if (marks && is_named(*watch, name)) {
				watch->set_told(board.events.tally(watch->id()).changed);
			}
		}
	}
	std::sort(wanted.begin(), wanted.end());
	wanted.erase(std::unique(wanted.begin(), wanted.end()), wanted.end());
	for (const std::int64_t one : wanted) {
		if (const WatchEvent *event = board.events.find(one)) {
			told.events.push_back(*event);
		}
	}
	return told;
}

EventPicture LiveWatches::picture_of(const std::string &client, std::int64_t number) {
	const WatchEvent *event = board_of(client).events.find(number);
	return event == nullptr ? EventPicture() : event->picture;
}

MomentTold LiveWatches::moment_of(const Board &board, const LiveWatch &watch, std::int64_t from, std::int64_t to) const {
	MomentTold told;
	told.now = Clock::now();
	told.now_usec = now_usec();
	told.from_usec = from;
	told.to_usec = std::min(to, told.now_usec);
	told.watch = described(watch, board, told.now_usec);
	for (const std::unique_ptr<LiveWatch> &one : board.watches) {
		told.watches.push_back(described(*one, board, told.now_usec));
	}
	// A condition that is still open can have ended with its watch before the span. `Moment` knows that.
	std::copy_if(board.events.kept().begin(), board.events.kept().end(), std::back_inserter(told.events), [&told](const WatchEvent &event) {
		return event.began_usec <= told.to_usec && (event.ended_usec == WatchEvent::STILL_OPEN || event.ended_usec >= told.from_usec);
	});
	if (told.watch.records_long_frames) {
		told.long_frames = long_frames_.frames().between(from, told.to_usec, watch.plan().over_ms, Moment::MOST_LONG_FRAMES, long_frames_.open());
	}
	return told;
}

std::optional<MomentTold> LiveWatches::before(const std::string &client, const std::string &name, std::string &problem) {
	const Board &board = board_of(client);
	const LiveWatch *found = nullptr;
	std::string names;
	for (const std::unique_ptr<LiveWatch> &watch : board.watches) {
		if (watch->runs() && is_named(*watch, name)) {
			names += (names.empty() ? "" : ", ") + watch->plan().name;
			found = found == nullptr ? watch.get() : found;
		}
	}
	if (found == nullptr) {
		problem = (name.empty() ? std::string("No watch of yours runs") : "No watch " + name + " of yours runs") +
				", so nothing was recorded. Begin one first, such as {\"action\": \"watch\", \"name\": \"look\", \"on\": \"log\", \"names\": [\"frame.mean\"], \"long_frames\": true, \"run_s\": 600}.";
		return std::nullopt;
	}
	if (names != found->plan().name) {
		problem = "Several watches of yours run: " + names + ". Give the `name` of one.";
		return std::nullopt;
	}
	long_frames_.look();
	const std::int64_t now = now_usec();
	MomentTold told = moment_of(board, *found, now - WatchRing::BEFORE_USEC, now);
	told.record = found->record(told.from_usec);
	return told;
}

std::optional<MomentTold> LiveWatches::around(const std::string &client, std::int64_t number) {
	const Board &board = board_of(client);
	const WatchEvent *event = board.events.find(number);
	if (event == nullptr) {
		return std::nullopt;
	}
	const auto watch = std::find_if(board.watches.begin(), board.watches.end(), [event](const auto &one) { return one->id() == event->watch; });
	if (watch == board.watches.end()) {
		return std::nullopt;
	}
	long_frames_.look();
	return moment_of(board, **watch, event->began_usec - WatchRing::BEFORE_USEC, event->began_usec + WatchRing::AFTER_USEC);
}

std::vector<std::string> LiveWatches::lines(std::string (*line)(const WatchTold &, std::int64_t), const KeptNames &except) {
	std::vector<std::string> lines;
	const std::int64_t now = now_usec();
	for (const auto &[client, board] : boards_) {
		for (const std::unique_ptr<LiveWatch> &watch : board.watches) {
			const bool is_told = client == except.client && watch->plan().is_whole_run && std::find(except.names.begin(), except.names.end(), watch->plan().name) != except.names.end();
			if (watch->runs() && !is_told) {
				lines.push_back(line(described(*watch, board, now), now));
			}
		}
	}
	return lines;
}

std::vector<WatchTold> LiveWatches::runs(const KeptNames &kept) const {
	std::vector<WatchTold> runs;
	const auto board = boards_.find(kept.client);
	if (board == boards_.end()) {
		return runs;
	}
	const std::int64_t now = now_usec();
	const auto &watches = board->second.watches;
	for (const std::string &name : kept.names) {
		// The newest one of this name.
		const auto watch = std::find_if(watches.rbegin(), watches.rend(), [&name](const auto &one) { return one->plan().is_whole_run && one->plan().name == name; });
		if (watch != watches.rend()) {
			runs.push_back(described(**watch, board->second, now));
		}
	}
	return runs;
}

std::vector<RunVerdict> LiveWatches::end_runs() {
	std::vector<RunVerdict> verdicts;
	const std::int64_t now = now_usec();
	// What the log got since the last frame, such as the errors of the end itself.
	hand_out_log(now);
	for (auto &[client, board] : boards_) {
		KeptNames kept{ client, {} };
		for (const std::unique_ptr<LiveWatch> &watch : board.watches) {
			if (!watch->plan().is_whole_run) {
				continue;
			}
			if (watch->runs()) {
				finish(board, *watch, WatchEnd::GAME_ENDED, now);
			}
			if (std::find(kept.names.begin(), kept.names.end(), watch->plan().name) == kept.names.end()) {
				kept.names.push_back(watch->plan().name);
			}
		}
		for (const WatchTold &watch : runs(kept)) {
			verdicts.push_back({ client, watch.name, run_text(watch, now) });
		}
	}
	update_hold();
	return verdicts;
}

std::optional<std::int64_t> LiveWatches::begin_reading(const std::vector<std::string> &names, std::int64_t last_usec, std::vector<std::string> &unknown) {
	Reading reading;
	for (const std::string &name : names) {
		if (const std::optional<std::uint32_t> slot = figures_.take(name)) {
			reading.slots.push_back(*slot);
		} else {
			unknown.push_back(name);
		}
	}
	if (!unknown.empty()) {
		let_go(reading.slots);
		return std::nullopt;
	}
	figures_.apply();
	reading.number = ++last_reading_;
	reading.last_usec = last_usec;
	reading.ready_usec = now_usec() + last_usec;
	readings_.push_back(std::move(reading));
	update_hold();
	return last_reading_;
}

std::optional<std::vector<LiveWatches::Read>> LiveWatches::end_reading(std::int64_t number) {
	std::vector<Read> lines;
	const auto reading = std::find_if(readings_.begin(), readings_.end(), [number](const Reading &one) { return one.number == number; });
	if (reading == readings_.end()) {
		return lines;
	}
	if (now_usec() < reading->ready_usec) {
		return std::nullopt;
	}
	for (const std::uint32_t slot : reading->slots) {
		const Figure &figure = figures_.figure(slot);
		lines.push_back({ { figures_.id(slot), figure.unit, figure.precision }, figure.higher_is_worse, figures_.values()[slot], figures_.samples(slot, reading->last_usec) });
	}
	const std::vector<std::uint32_t> slots = std::move(reading->slots);
	readings_.erase(reading);
	let_go(slots);
	update_hold();
	return lines;
}

void LiveWatches::forget(const std::string &client) {
	end(client, "");
	boards_.erase(client);
}

void LiveWatches::clear() {
	while (!boards_.empty()) {
		forget(std::string(boards_.begin()->first));
	}
	for (const Reading &reading : std::exchange(readings_, {})) {
		let_go(reading.slots);
	}
	long_frames_.clear();
	pictures_.clear();
	update_hold();
}

std::vector<std::string> LiveWatches::held_lines() {
	return lines(&line_for_person);
}

std::size_t LiveWatches::held_count() const {
	std::size_t count = 0;
	for (const auto &[client, board] : boards_) {
		count += board.running();
	}
	return count;
}

void LiveWatches::end_all() {
	for_each_running([this](Board &board, LiveWatch &watch) { finish(board, watch, WatchEnd::BY_PERSON, now_usec()); });
	update_hold();
}

void LiveWatches::on_shared_frame() {
	shared().on_frame();
}

void LiveWatches::update_hold() {
	const bool has_work = !readings_.empty() || held_count() > 0 || pictures_.is_busy();
	if (has_work == is_called_) {
		return;
	}
	const godot::Callable frame = callable_mp_static(&LiveWatches::on_shared_frame);
	if (!has_work) {
		is_called_ = false;
		if (godot::Object *tree = godot::ObjectDB::get_instance(tree_id_)) {
			tree->disconnect(SIGNAL_PROCESS, frame);
		}
		return;
	}
	if (godot::SceneTree *tree = running_tree()) {
		tree->connect(SIGNAL_PROCESS, frame);
		tree_id_ = godot::ObjectID(tree->get_instance_id());
		rows_.reset();
		is_called_ = true;
	}
}

void LiveWatches::hand_out_log(std::int64_t now) {
	if (!log_.has_watch()) {
		return;
	}
	log_.take(came_);
	for (LogMatches::Match &match : came_) {
		for (auto &[client, board] : boards_) {
			const auto watch = std::find_if(board.watches.begin(), board.watches.end(), [&match](const auto &one) { return one->id() == match.watch; });
			if (watch == board.watches.end()) {
				continue;
			}
			if (match.text.empty()) {
				(*watch)->note_uncounted(board.events, now, match.count);
			} else {
				(*watch)->note(board.events, now, std::move(match.text), match.is_cut, match.count, std::numeric_limits<double>::quiet_NaN());
			}
		}
	}
}

void LiveWatches::on_press(const PersonMarks::Press &press) {
	std::vector<MarkPictures::Target> wanted;
	std::vector<MarkPictures::Target> refused;
	bool is_kept = false;
	for_each_running([&](Board &board, LiveWatch &watch) {
		if (watch.key() != press.key) {
			return;
		}
		const LiveWatch::Marked marked = watch.mark(board.events, press);
		is_kept = is_kept || marked.is_kept;
		if (marked.event != 0) {
			(watch.plan().takes_pictures ? wanted : refused).push_back({ watch.id(), marked.event });
		}
	});
	// Before the card changes, so the picture shows what the person saw.
	MarkPictures::Begun begun;
	if (!wanted.empty()) {
		begun = pictures_.begin(wanted);
	}
	for (const MarkPictures::Target &target : wanted) {
		set_picture(target, { begun.problem.empty() ? EventPicture::State::COMES : EventPicture::State::FAILED, nullptr, begun.problem, begun.stopped_us });
	}
	for (const MarkPictures::Target &target : refused) {
		set_picture(target, { EventPicture::State::NOT_ALLOWED, nullptr, {}, begun.stopped_us });
	}
	// The person is told so only where it is true.
	if (is_kept) {
		marks_.confirm(press);
	}
}

void LiveWatches::hand_out_pictures() {
	const std::optional<MarkPictures::Done> done = pictures_.look();
	if (!done.has_value()) {
		return;
	}
	const bool is_here = done->file->problem.empty();
	for (const MarkPictures::Target &target : done->targets) {
		set_picture(target, { is_here ? EventPicture::State::HERE : EventPicture::State::FAILED, is_here ? done->file : nullptr, done->file->problem });
	}
	update_hold();
}

void LiveWatches::set_picture(const MarkPictures::Target &target, const EventPicture &picture) {
	// The watch may have ended since the press, or its agent may be gone.
	for (auto &[client, board] : boards_) {
		if (std::any_of(board.watches.begin(), board.watches.end(), [&target](const auto &watch) { return watch->id() == target.watch; })) {
			board.events.set_picture(target.event, picture);
		}
	}
}

void LiveWatches::take_new_budgets() {
	bool is_one_new = false;
	for_each_running([&](Board &board, LiveWatch &watch) {
		if (watch.wants_figures()) {
			const std::size_t whole = static_cast<std::size_t>(board.limits[WatchLimit::MEMORY_KIB]) * KIB;
			watch.take_figures(figures_, whole - std::min(whole, board.ring_bytes()));
			share_memory(board);
			is_one_new = true;
		}
	});
	if (is_one_new) {
		figures_.apply();
	}
}

void LiveWatches::on_frame() {
	Clock::time_point began = Clock::now();
	LiveWatch::Frame frame;
	frame.now_usec = now_usec();
	// The figures keep the time of the rows, so a row never has a value from before.
	frame.is_row = figures_.holding() ? figures_.on_frame(frame.now_usec) : rows_.due(frame.now_usec);
	frame.figures = figures_.values();
	hand_out_log(frame.now_usec);
	hand_out_pictures();
	if (frame.is_row) {
		long_frames_.look();
		marks_.update(frame.now_usec);
	}
	bool is_one_over = false;
	// What all of them need is a part of the cost of each.
	const auto passed_nsec = [&began] {
		const Clock::time_point now = Clock::now();
		return std::chrono::duration_cast<std::chrono::nanoseconds>(now - std::exchange(began, now)).count();
	};
	const std::int64_t shared_nsec = passed_nsec() / static_cast<std::int64_t>(std::max<std::size_t>(held_count(), 1));
	for_each_running([&](Board &board, LiveWatch &watch) {
		watch.on_frame(frame, board.events);
		is_one_over = is_one_over || watch.is_over(frame.now_usec);
		watch.add_cost(shared_nsec + passed_nsec());
	});
	take_new_budgets();
	const bool has_headset = frame.is_row && marks_.is_held() && runs_in_headset();
	if (is_one_over || has_headset) {
		for_each_running([&](Board &board, LiveWatch &watch) {
			if (watch.is_over(frame.now_usec)) {
				finish(board, watch, WatchEnd::TIME_OVER, frame.now_usec);
			} else if (has_headset && watch.key().has_value()) {
				finish(board, watch, WatchEnd::HEADSET, frame.now_usec);
				is_one_over = true;
			}
		});
	}
	for (std::size_t index = readings_.size(); index-- > 0;) {
		if (frame.now_usec >= readings_[index].ready_usec + FETCH_USEC) {
			let_go(readings_[index].slots);
			readings_.erase(readings_.begin() + static_cast<std::ptrdiff_t>(index));
			is_one_over = true;
		}
	}
	if (is_one_over) {
		update_hold();
	}
}

} // namespace gubbins::remote
