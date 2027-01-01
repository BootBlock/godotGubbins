#include "core/figures/gubbins_figure_reader.h"

#include <algorithm>
#include <limits>

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/gubbins_host.h"
#include "core/logic/value_summary.h"
#include "core/running_tree.h"
#include "core/text.h"

namespace gubbins {

namespace {

const char *const SIGNAL_PROCESS = "process_frame";
constexpr double USEC_A_SECOND = 1'000'000.0;

} // namespace

void GubbinsFigureReader::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_static_method("GubbinsFigureReader", D_METHOD("get_known_ids"), &GubbinsFigureReader::get_known_ids);
	ClassDB::bind_method(D_METHOD("set_ids", "ids"), &GubbinsFigureReader::set_ids);
	ClassDB::bind_method(D_METHOD("get_ids"), &GubbinsFigureReader::get_ids);
	ClassDB::bind_method(D_METHOD("acquire"), &GubbinsFigureReader::acquire);
	ClassDB::bind_method(D_METHOD("release"), &GubbinsFigureReader::release);
	ClassDB::bind_method(D_METHOD("is_held"), &GubbinsFigureReader::is_held);
	ClassDB::bind_method(D_METHOD("get_value", "id"), &GubbinsFigureReader::get_value);
	ClassDB::bind_method(D_METHOD("get_summary", "id", "seconds"), &GubbinsFigureReader::get_summary, DEFVAL(2.0));
}

GubbinsFigureReader::~GubbinsFigureReader() {
	release();
}

godot::PackedStringArray GubbinsFigureReader::get_known_ids() {
	return LiveFigures::known_ids();
}

godot::PackedStringArray GubbinsFigureReader::set_ids(const godot::PackedStringArray &ids) {
	godot::PackedStringArray unknown;
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	ids_.clear();
	for (const godot::String &id : ids) {
		const std::optional<Figure> figure = resolve_figure(utf8_of(id), *host.ptr());
		if (!figure.has_value() || figure->kind != FigureKind::VALUE) {
			unknown.push_back(id);
		} else if (!ids_.has(id)) {
			ids_.push_back(id);
		}
	}
	if (is_called_) {
		release();
		acquire();
	}
	return unknown;
}

godot::PackedStringArray GubbinsFigureReader::get_ids() const {
	return ids_;
}

bool GubbinsFigureReader::acquire() {
	if (is_called_) {
		return true;
	}
	godot::SceneTree *tree = running_tree();
	if (tree == nullptr) {
		return false;
	}
	for (const godot::String &id : ids_) {
		// The module of one may have ended since the ids were set.
		if (const std::optional<std::uint32_t> slot = figures_.take(utf8_of(id))) {
			reads_.push_back({ id, *slot });
		}
	}
	figures_.apply();
	if (reads_.empty()) {
		return false;
	}
	tree->connect(SIGNAL_PROCESS, callable_mp(this, &GubbinsFigureReader::on_frame));
	tree_id_ = godot::ObjectID(tree->get_instance_id());
	is_called_ = true;
	return true;
}

void GubbinsFigureReader::let_go() {
	for (const Read &read : reads_) {
		figures_.let_go(read.slot);
	}
	reads_.clear();
	figures_.apply();
}

void GubbinsFigureReader::release() {
	if (!is_called_) {
		return;
	}
	is_called_ = false;
	if (godot::Object *tree = godot::ObjectDB::get_instance(tree_id_)) {
		tree->disconnect(SIGNAL_PROCESS, callable_mp(this, &GubbinsFigureReader::on_frame));
	}
	let_go();
}

void GubbinsFigureReader::on_frame() {
	figures_.on_frame(static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec()));
}

std::optional<std::uint32_t> GubbinsFigureReader::slot_of(const godot::String &id) const {
	const auto read = std::find_if(reads_.begin(), reads_.end(), [&id](const Read &one) { return one.id == id; });
	return read == reads_.end() ? std::nullopt : std::optional(read->slot);
}

double GubbinsFigureReader::get_value(const godot::String &id) const {
	const std::optional<std::uint32_t> slot = slot_of(id);
	return slot.has_value() ? figures_.values()[*slot] : std::numeric_limits<double>::quiet_NaN();
}

godot::Dictionary GubbinsFigureReader::get_summary(const godot::String &id, double seconds) const {
	godot::Dictionary told;
	const std::optional<std::uint32_t> slot = slot_of(id);
	if (!slot.has_value()) {
		return told;
	}
	const double most = static_cast<double>(LiveFigures::HISTORY_USEC) / USEC_A_SECOND;
	LiveFigures::Samples samples = figures_.samples(*slot, static_cast<std::int64_t>(std::clamp(seconds, 0.0, most) * USEC_A_SECOND));
	const logic::ValueSummary summary = logic::summed_up(samples.values, figures_.figure(*slot).higher_is_worse);
	told["samples"] = static_cast<int64_t>(summary.samples);
	told["seconds"] = samples.seconds;
	told["is_every_frame"] = samples.is_every_frame;
	const auto add = [&told](const char *name, const std::optional<double> &value) {
		if (value.has_value()) {
			told[name] = *value;
		}
	};
	add("middle", summary.middle);
	add("worst", summary.worst);
	add("worst_share", summary.worst_share);
	return told;
}

} // namespace gubbins
