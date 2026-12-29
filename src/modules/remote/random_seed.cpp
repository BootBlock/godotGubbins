#include "modules/remote/random_seed.h"

#include <atomic>

#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include "core/running_tree.h"

namespace gubbins {

namespace {

enum class State : std::uint8_t {
	NOT_WANTED,
	WAITS,
	SET,
};

std::int64_t wanted = 0;
/// Files load on several threads.
std::atomic<State> state{ State::NOT_WANTED };
godot::Ref<GubbinsRandomSeed> watcher;

} // namespace

void GubbinsRandomSeed::set(std::int64_t seed) {
	wanted = seed;
	state = State::WAITS;
	watcher.instantiate();
	godot::ResourceLoader::get_singleton()->add_resource_format_loader(watcher, true);
}

void GubbinsRandomSeed::set_late() {
	State waits = State::WAITS;
	if (state.compare_exchange_strong(waits, State::SET)) {
		godot::UtilityFunctions::seed(wanted);
	}
}

bool GubbinsRandomSeed::is_set() {
	return state == State::SET;
}

void GubbinsRandomSeed::close() {
	if (watcher.is_valid()) {
		godot::ResourceLoader::get_singleton()->remove_resource_format_loader(watcher);
		watcher.unref();
	}
	state = State::NOT_WANTED;
}

bool GubbinsRandomSeed::_recognize_path(const godot::String & /*path*/, const godot::StringName & /*type*/) const {
	if (state == State::WAITS && running_tree() != nullptr) {
		set_late();
	}
	return false;
}

} // namespace gubbins
