#include "modules/remote/live_watch.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include <godot_cpp/classes/time.hpp>

#include "core/agent_findings.h"
#include "core/hitch_marks.h"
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

std::unique_ptr<LiveWatch> LiveWatch::make(std::uint32_t id, WatchPlan plan, LiveFigures &figures, std::string &problem) {
	std::unique_ptr<LiveWatch> watch(new LiveWatch(id, std::move(plan)));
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
	if (asked.on == WatchOn::LONG_FRAME) {
		HitchMarks *hitches = hitch_marks();
		if (hitches == nullptr || !hitches->hold()) {
			problem = "This game records no long frames, because its library or its project has no Capture, or the Project Setting `gubbins/capture/hitches` is off. Use `on` figure with frame.worst.";
			return nullptr;
		}
		watch->holds_hitches_ = true;
		hitches->add_limit(asked.over_ms);
		watch->seen_ = hitches->frames().empty() ? 0 : hitches->frames().back();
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
	watch->starts_usec_ = now + usec_of(asked.after_s);
	watch->until_usec_ = now + usec_of(asked.run_s);
	watch->judged_usec_ = watch->starts_usec_;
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

void LiveWatch::let_go() {
	if (HitchMarks *hitches = hitch_marks(); std::exchange(holds_hitches_, false) && hitches != nullptr) {
		hitches->drop_limit(plan_.over_ms);
		hitches->release();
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
		for (std::size_t column = 0; column < slots_.size(); ++column) {
			if (slots_[column].has_value()) {
				row_[column] = frame.figures[*slots_[column]];
			}
		}
	}
	const bool reads = frame.is_row || plan_.reads_each_frame();
	if (reads) {
		read_nodes(frame);
	}
	if (frame.is_row && ring_.has_value()) {
		ring_->add(frame.now_usec, row_);
	}
	if (frame.now_usec >= starts_usec_) {
		if (reads && plan_.on == WatchOn::FIGURE) {
			judge(frame, events);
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
	const bool holds = trigger::holds(trigger::evaluate(plan_.program, state_, row_, frame.now_usec));
	const trigger::FindingChange change = sustain_.update(holds, std::exchange(judged_usec_, frame.now_usec), frame.now_usec, plan_.program.sustain_usec);
	const double worst = row_[plan_.worst_column];
	if (change == trigger::FindingChange::RAISED) {
		open_ = events.begin(id_, frame.now_usec, worst);
		held_since_usec_ = open_ == 0 ? frame.now_usec : 0;
		expect_record(open_, frame.now_usec);
	} else if (change == trigger::FindingChange::RESOLVED) {
		events.end(open_, frame.now_usec);
		open_ = 0;
		held_since_usec_ = 0;
	} else if (held_since_usec_ != 0) {
		open_ = events.begin_held(id_, frame.now_usec, held_since_usec_, worst);
		if (open_ != 0) {
			held_since_usec_ = 0;
			expect_record(open_, frame.now_usec);
		}
	} else if (open_ != 0) {
		events.go_on(open_, worst);
	}
}

void LiveWatch::note(WatchEvents &events, std::int64_t now_usec, std::string text, bool is_cut, std::int64_t count, double worst) {
	if (now_usec < starts_usec_) {
		return;
	}
	expect_record(events.begin(id_, now_usec, worst, std::move(text), is_cut, count), now_usec);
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
	const HitchMarks *hitches = hitch_marks();
	if (hitches == nullptr) {
		return;
	}
	for (const std::int64_t frame : hitches->frames()) {
		if (frame <= seen_) {
			continue;
		}
		seen_ = frame;
		const HitchMarks::Note told = hitches->note(frame);
		if (told.part.is_empty()) {
			continue;
		}
		std::string text = "largest part " + utf8_of(told.part) + ", top scope " + (told.scope.is_empty() ? std::string("none") : utf8_of(told.scope));
		if ((plan_.over_ms > 0.0 ? told.peak_ms >= plan_.over_ms : told.is_long_here) && text.find(plan_.match) != std::string::npos) {
			note(events, now_usec, std::move(text), false, 1, told.peak_ms);
		}
	}
}

void LiveWatch::expect_record(std::int64_t number, std::int64_t now_usec) {
	if (number == 0 || !ring_.has_value()) {
		return;
	}
	expects_.push_back({ number, now_usec + WatchRing::AFTER_USEC });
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
	if (!expects_.empty()) {
		keep_records(expects_.back().usec, events);
	}
	ring_.reset();
	slots_.assign(slots_.size(), std::nullopt);
	end_ = end;
	is_end_new_ = end == WatchEnd::TIME_OVER;
	until_usec_ = now_usec;
	let_go();
}

std::vector<WatchTold::Gone> LiveWatch::gone(std::int64_t now_usec) const {
	std::vector<WatchTold::Gone> gone;
	for (const NodeNumber &number : nodes_) {
		if (runs() && number.gone_usec != 0) {
			gone.push_back({ columns_[number.column].name, static_cast<double>(now_usec - number.gone_usec) / 1e6 });
		}
	}
	return gone;
}

} // namespace gubbins::remote
