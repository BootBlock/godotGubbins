#include "modules/remote/live_watch.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include <godot_cpp/classes/time.hpp>

#include "core/agent_findings.h"
#include "core/text.h"
#include "modules/remote/node_access.h"

namespace gubbins::remote {

namespace {

constexpr double NO_VALUE = std::numeric_limits<double>::quiet_NaN();
constexpr int NODE_PLACES = 3;

std::int64_t usec_of(std::int64_t seconds) {
	return seconds * 1'000'000;
}

WatchSeverity severity_of(const std::string &finding) {
	return finding == "critical" ? WatchSeverity::MOST : finding == "warning" ? WatchSeverity::WARNING : WatchSeverity::LEAST;
}

/// The one number that a condition compares: the value, or the length of a vector.
double number_of(const Reading &reading) {
	const std::size_t part = reading.kind == ValueKind::NONE ? MOST_PARTS : ranged_part(reading.kind);
	return part == MOST_PARTS ? NO_VALUE : reading.parts[part];
}

/// The value of a node that is there, or the reason why a condition cannot read it.
std::string problem_of(const WatchPlan::NodeNumber &asked, NodeValue &value) {
	Answer refusal;
	const godot::Node *node = node_at(asked.path, refusal);
	if (node == nullptr) {
		return refusal.text;
	}
	value.node = godot::ObjectID(node->get_instance_id());
	bool is_there = false;
	const godot::Variant now = value.read(node, is_there);
	if (!is_there) {
		return asked.path + " has no property " + asked.property + ". Use `inspect` with `view` node to see what it has.";
	}
	const Reading reading = take_apart(now);
	if (reading.kind == ValueKind::NONE) {
		return asked.path + " " + asked.property + " is of the type " + utf8_of(godot::Variant::get_type_name(now.get_type())) + "." + part_advice(asked.property, now.get_type());
	}
	if (ranged_part(reading.kind) == MOST_PARTS) {
		return asked.path + " " + asked.property + " has several numbers. Name one part, such as " + asked.property + ":" + part_name(reading.kind, 0) + ".";
	}
	return {};
}

} // namespace

std::unique_ptr<LiveWatch> LiveWatch::make(std::uint32_t id, WatchPlan plan, LiveFigures &figures, LongFrameReader &long_frames, PersonMarks &marks, std::string &problem) {
	std::unique_ptr<LiveWatch> watch(new LiveWatch(id, std::move(plan), long_frames, marks));
	const WatchPlan &asked = watch->plan_;
	for (const WatchPlan::NodeNumber &number : asked.values) {
		NodeNumber node{ number.column, NodeValue::named(number.path, number.property), 0 };
		problem = problem_of(number, node.value);
		if (!problem.empty()) {
			return nullptr;
		}
		watch->nodes_.push_back(std::move(node));
	}
	if (asked.on == WatchOn::FINDING && agent_findings_source() == nullptr) {
		problem = "This game has no findings, because its library or its project has no Diagnose or no Guide. Use `performance` with `action` findings for the reason.";
		return nullptr;
	}
	if (asked.records_long_frames()) {
		watch->holds_long_frames_ = watch->records_long_frames_ = long_frames.hold(asked.over_ms);
		if (!watch->holds_long_frames_ && asked.needs_long_frames()) {
			problem = "This game records no long frames, because its library or its project has no Capture, or the Project Setting `gubbins/capture/hitches` is off. " +
					std::string(asked.on == WatchOn::LONG_FRAME ? "Use `on` figure with frame.worst." : "Leave `long_frames` out.");
			return nullptr;
		}
	}
	if (asked.on == WatchOn::PERSON) {
		watch->key_ = marks.hold(asked.key, problem);
		if (!watch->key_.has_value()) {
			return nullptr;
		}
		watch->holds_key_ = true;
	}
	for (std::size_t column = 0; column < asked.columns.size(); ++column) {
		const std::string &name = asked.columns[column];
		if (column < asked.values.size()) {
			watch->slots_.emplace_back();
			watch->columns_.push_back({ name, logic::ValueUnit::NONE, NODE_PLACES });
			continue;
		}
		const std::optional<std::uint32_t> slot = figures.take(name);
		if (!slot.has_value()) {
			for (const std::uint32_t taken : watch->slots()) {
				figures.let_go(taken);
			}
			problem = "No figure has the name " + name + ". Use `figures` without `names` for the groups, or with a part of a name and *.";
			return nullptr;
		}
		const Figure &figure = figures.figure(*slot);
		watch->slots_.push_back(slot);
		watch->columns_.push_back({ name, figure.unit, figure.precision });
	}
	if (asked.on == WatchOn::FIGURE) {
		for (const std::optional<std::uint32_t> &slot : watch->slots_) {
			watch->needs_.push_back(slot.has_value() ? need_to_read(figures.figure(*slot)) : FigureNeed::NOTHING);
			watch->needs_renderer_ = watch->needs_renderer_ || watch->needs_.back() != FigureNeed::NOTHING;
			watch->needs_picture_ = watch->needs_picture_ || watch->needs_.back() == FigureNeed::PICTURE;
		}
	}
	if (asked.on == WatchOn::BUDGET) {
		watch->budgets_ = std::make_unique<BudgetWatch>(asked, watch->columns_);
	}
	if (!asked.columns.empty()) {
		watch->row_.assign(asked.columns.size(), NO_VALUE);
		watch->ring_.emplace(asked.columns.size());
	}
	watch->state_ = trigger::ProgramState(asked.program, FRAME_INTERVAL_USEC);
	if (asked.higher_is_worse.has_value()) {
		watch->higher_is_worse_ = *asked.higher_is_worse;
	} else if (asked.on == WatchOn::FIGURE && watch->slots_[asked.worst_column].has_value()) {
		watch->higher_is_worse_ = figures.figure(*watch->slots_[asked.worst_column]).higher_is_worse;
	}
	const std::int64_t now = static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec());
	watch->began_usec_ = now;
	watch->starts_usec_ = now + usec_of(asked.after_s);
	watch->until_usec_ = asked.is_whole_run ? std::numeric_limits<std::int64_t>::max() : now + usec_of(asked.run_s);
	watch->judged_usec_ = watch->starts_usec_;
	if (asked.on == WatchOn::LONG_FRAME) {
		// What came before is not for this watch.
		long_frames.look();
		watch->seen_ = long_frames.frames().last_number();
	}
	if (asked.on == WatchOn::FINDING) {
		agent_findings_source()->hold();
		watch->holds_findings_ = true;
		watch->seen_ = agent_findings_source()->newest_number();
	}
	return watch;
}

LiveWatch::~LiveWatch() {
	let_go();
}

void LiveWatch::take_figures(LiveFigures &figures, std::size_t most_bytes) {
	const std::size_t had = ring_bytes();
	const auto column_of = [this](const std::string &id) {
		return static_cast<std::size_t>(std::find_if(columns_.begin(), columns_.end(), [&id](const WatchColumn &column) { return column.name == id; }) - columns_.begin());
	};
	std::size_t left_out = 0;
	for (const std::string &id : budgets_->missing()) {
		std::vector<std::string> wanted;
		const auto want = [&](const std::string &one) {
			if (column_of(one) == columns_.size() && std::find(wanted.begin(), wanted.end(), one) == wanted.end()) {
				wanted.push_back(one);
			}
		};
		want(id);
		if (BudgetWatch::needs_frame_figures_for(id)) {
			std::for_each(FRAME_FIGURES.begin(), FRAME_FIGURES.end(), want);
		}
		if (2 * (WatchRing::bytes_of(columns_.size() + wanted.size()) - had) > most_bytes) {
			++left_out;
			continue;
		}
		for (const std::string &one : wanted) {
			if (const std::optional<std::uint32_t> slot = figures.take(one)) {
				slots_.push_back(slot);
				columns_.push_back({ one, figures.figure(*slot).unit, figures.figure(*slot).precision });
			}
		}
		if (const std::size_t column = column_of(id); column < columns_.size()) {
			budgets_->add(column, id);
		}
	}
	budgets_->forget_missing(left_out);
	budgets_->find_frame_figures(columns_);
	row_.resize(columns_.size(), NO_VALUE);
	ring_->widen(columns_.size());
}

void LiveWatch::let_go() {
	if (std::exchange(holds_long_frames_, false)) {
		long_frames_.release(plan_.over_ms);
	}
	if (std::exchange(holds_key_, false)) {
		marks_.release(*key_);
	}
	if (AgentFindingsSource *source = agent_findings_source(); std::exchange(holds_findings_, false) && source != nullptr) {
		source->release();
	}
}

std::vector<std::uint32_t> LiveWatch::slots() const {
	std::vector<std::uint32_t> slots;
	for (const std::optional<std::uint32_t> &slot : slots_) {
		if (slot.has_value()) {
			slots.push_back(*slot);
		}
	}
	return slots;
}

void LiveWatch::read_figures(const Frame &frame) {
	no_picture_ = needs_renderer_ ? why_no_picture(needs_picture_) : NoPicture();
	for (std::size_t column = 0; column < slots_.size(); ++column) {
		if (slots_[column].has_value()) {
			// The engine gives 0 or an old value there.
			const bool says_nothing = needs_renderer_ && no_picture_.of(needs_[column]).has_value();
			row_[column] = says_nothing ? NO_VALUE : frame.figures[*slots_[column]];
		}
	}
}

void LiveWatch::note_answer(bool is_known, std::int64_t since_usec) {
	unknown_.looked_usec += since_usec;
	if (is_known) {
		return;
	}
	unknown_.usec += since_usec;
	const auto missing = std::find_if(plan_.program.ops.begin(), plan_.program.ops.end(), [this](const trigger::Op &op) { return op.code == trigger::OpCode::METRIC && std::isnan(row_[op.operand]); });
	// Without one, the condition has all values and still needs time, as a slope does.
	if (missing != plan_.program.ops.end()) {
		unknown_.column = missing->operand;
		unknown_.why = no_picture_.of(needs_[missing->operand]).value_or(NotJudged::NO_VALUE);
	}
}

void LiveWatch::read_nodes(const Frame &frame) {
	for (NodeNumber &number : nodes_) {
		const godot::Node *node = number.value.known();
		if (node == nullptr && frame.is_row) {
			node = find_node(number.value.path);
			if (node != nullptr) {
				number.value.node = godot::ObjectID(node->get_instance_id());
			}
		}
		if (node == nullptr) {
			number.gone_usec = number.gone_usec == 0 ? frame.now_usec : number.gone_usec;
			row_[number.column] = NO_VALUE;
			continue;
		}
		number.gone_usec = 0;
		bool is_there = false;
		const godot::Variant value = number.value.read(node, is_there);
		row_[number.column] = is_there ? number_of(take_apart(value)) : NO_VALUE;
	}
}

void LiveWatch::on_frame(const Frame &frame, WatchEvents &events) {
	if (frame.is_row) {
		judge_last_row(events);
		read_figures(frame);
	}
	const bool reads = frame.is_row || plan_.reads_each_frame();
	if (reads) {
		read_nodes(frame);
	}
	if (frame.is_row && holds_long_frames_ && long_frames_since_usec_ == 0 && long_frames_.is_ready(plan_.over_ms)) {
		long_frames_since_usec_ = frame.now_usec;
	}
	if (frame.is_row && ring_.has_value()) {
		ring_->add(frame.now_usec, row_);
	}
	if (frame.now_usec >= starts_usec_) {
		if (reads && plan_.on == WatchOn::FIGURE) {
			judge(frame, events);
		} else if (budgets_ != nullptr) {
			if (frame.is_row) {
				budgets_->begin_row(frame.now_usec, events);
			}
			if (frame.is_row || row_waits_) {
				expect_records(budgets_->judge(row_, id_, events));
				row_waits_ = budgets_->has_row();
			}
		} else if (frame.is_row && plan_.on == WatchOn::FINDING) {
			look_at_findings(frame.now_usec, events);
		} else if (frame.is_row && plan_.on == WatchOn::LONG_FRAME) {
			look_at_long_frames(frame.now_usec, events);
		}
	}
	if (!expects_.empty() && frame.now_usec >= expects_.front().usec) {
		keep_records(frame.now_usec, events);
	}
}

void LiveWatch::judge(const Frame &frame, WatchEvents &events) {
	const double answer = trigger::evaluate(plan_.program, state_, row_, frame.now_usec);
	const std::int64_t last_usec = std::exchange(judged_usec_, frame.now_usec);
	note_answer(!std::isnan(answer), frame.now_usec - last_usec);
	const trigger::FindingChange change = sustain_.update(trigger::holds(answer), last_usec, frame.now_usec, plan_.program.sustain_usec);
	const double worst = row_[plan_.worst_column];
	if (change == trigger::FindingChange::RAISED) {
		expect_record(episode_.begin(events, id_, frame.now_usec, worst), frame.now_usec);
	} else if (change == trigger::FindingChange::RESOLVED) {
		episode_.end(events, frame.now_usec);
	} else {
		expect_record(episode_.go_on(events, id_, frame.now_usec, worst), frame.now_usec);
	}
}

std::int64_t LiveWatch::note(WatchEvents &events, std::int64_t now_usec, std::string text, bool is_cut, std::int64_t count, double worst) {
	if (now_usec < starts_usec_) {
		return 0;
	}
	const std::int64_t number = events.begin(id_, now_usec, worst, std::move(text), is_cut, count);
	expect_record(number, now_usec);
	return number;
}

LiveWatch::Marked LiveWatch::mark(WatchEvents &events, const PersonMarks::Press &press) {
	if (const std::int64_t same = mark_run_.press(press.at_usec); same != 0 && events.repeat(same, press.at_usec)) {
		return { true, 0 };
	}
	const std::int64_t number = note(events, press.at_usec, press.text, false, 1, NO_VALUE);
	mark_run_.begin(number);
	return { number != 0, number };
}

void LiveWatch::look_at_findings(std::int64_t now_usec, WatchEvents &events) {
	AgentFindingsSource *source = agent_findings_source();
	if (source == nullptr || source->newest_number() == seen_) {
		return;
	}
	const std::int64_t seen = std::exchange(seen_, source->newest_number());
	for (const AgentFinding &finding : source->read().findings) {
		std::string text = finding.rule + ": " + finding.title;
		if (finding.number > seen && severity_of(finding.severity) >= plan_.least && text.find(plan_.match) != std::string::npos) {
			note(events, now_usec, std::move(text) + " (finding " + std::to_string(finding.number) + ", " + finding.severity + ")", false, 1, finding.costs_no_time ? NO_VALUE : finding.cost_ms);
		}
	}
}

void LiveWatch::look_at_long_frames(std::int64_t now_usec, WatchEvents &events) {
	for (const LongFrame &frame : long_frames_.frames().kept()) {
		// Those of the time `after_s` are kept too.
		if (frame.number > seen_ && frame.at_usec >= starts_usec_ && frame.counts(plan_.over_ms) && frame.text.find(plan_.match) != std::string::npos) {
			note(events, now_usec, frame.text, false, 1, frame.peak_ms);
		}
	}
	seen_ = long_frames_.frames().last_number();
}

void LiveWatch::expect_record(std::int64_t number, std::int64_t now_usec) {
	if (number == 0 || !ring_.has_value()) {
		return;
	}
	expects_.push_back({ number, now_usec + WatchRing::AFTER_USEC });
}

void LiveWatch::expect_records(const BudgetWatch::Begun &begun) {
	for (const std::int64_t number : begun.numbers) {
		expect_record(number, begun.usec);
	}
}

void LiveWatch::judge_last_row(WatchEvents &events) {
	if (budgets_ != nullptr) {
		expect_records(budgets_->judge_now(row_, id_, events));
	}
}

void LiveWatch::keep_records(std::int64_t until_usec, WatchEvents &events) {
	// Those whose time came between the same two rows have one record, because their rows are the same.
	const auto later = std::find_if(expects_.begin(), expects_.end(), [until_usec](const Expected &one) { return one.usec > until_usec; });
	const std::shared_ptr<const WatchRecord> record = ring_->record(expects_.front().usec - WatchRing::AFTER_USEC - WatchRing::BEFORE_USEC);
	for (auto one = expects_.begin(); one != later; ++one) {
		events.add_record(one->number, record);
	}
	expects_.erase(expects_.begin(), later);
}

void LiveWatch::finish(WatchEnd end, std::int64_t now_usec, WatchEvents &events) {
	judge_last_row(events);
	if (!expects_.empty()) {
		keep_records(expects_.back().usec, events);
	}
	ring_.reset();
	if (budgets_ != nullptr) {
		last_budgets_ = budgets_->told();
		budgets_.reset();
	}
	slots_.assign(slots_.size(), std::nullopt);
	end_ = end;
	is_end_new_ = end == WatchEnd::TIME_OVER || end == WatchEnd::HEADSET;
	until_usec_ = now_usec;
	let_go();
}

std::vector<WatchTold::Gone> LiveWatch::gone(std::int64_t now_usec) const {
	std::vector<WatchTold::Gone> gone;
	const std::int64_t until_usec = runs() ? now_usec : until_usec_;
	for (const NodeNumber &number : nodes_) {
		if (number.gone_usec != 0) {
			gone.push_back({ columns_[number.column].name, static_cast<double>(until_usec - number.gone_usec) / 1e6 });
		}
	}
	return gone;
}

} // namespace gubbins::remote
