#include "modules/remote/experiment_guard.h"

#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/memory.hpp>

#include "modules/remote/experiment.h"

namespace gubbins {

void GubbinsExperimentGuard::Pair::add(godot::Window &root) {
	remove();
	auto *first = memnew(GubbinsExperimentGuard);
	auto *last = memnew(GubbinsExperimentGuard);
	first_ = godot::ObjectID(first->get_instance_id());
	last_ = godot::ObjectID(last->get_instance_id());
	root.add_child(first, false, godot::Node::INTERNAL_MODE_FRONT);
	root.move_child(first, 0);
	root.add_child(last, false, godot::Node::INTERNAL_MODE_BACK);
}

void GubbinsExperimentGuard::Pair::remove() {
	for (godot::ObjectID *id : { &first_, &last_ }) {
		if (id->is_null()) {
			continue;
		}
		if (auto *guard = godot::Object::cast_to<GubbinsExperimentGuard>(godot::ObjectDB::get_instance(*id))) {
			// It leaves the tree later, and must not end the experiment that begins until then.
			guard->is_on_ = false;
			guard->queue_free();
		}
		*id = godot::ObjectID();
	}
}

void GubbinsExperimentGuard::_notification(int what) {
	if (is_on_ && (what == NOTIFICATION_WM_CLOSE_REQUEST || what == NOTIFICATION_EXIT_TREE)) {
		remote::Experiment::shared().end("The game ends.");
	}
}

} // namespace gubbins
