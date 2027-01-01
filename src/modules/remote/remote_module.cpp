#include <array>
#include <string_view>

#include <godot_cpp/core/class_db.hpp>

#include "core/module_definition.h"
#include "modules/remote/experiment_guard.h"
#include "modules/remote/gubbins_remote.h"
#include "modules/remote/live_watches.h"
#include "modules/remote/person_marks.h"
#include "modules/remote/random_seed.h"
#include "modules/remote/remote_link.h"

namespace {

constexpr std::array<std::string_view, 1> REMOTE_NEEDS{ "core" };

void register_remote_classes() {
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsRemote);
	GDREGISTER_INTERNAL_CLASS(gubbins::GubbinsRandomSeed);
	GDREGISTER_INTERNAL_CLASS(gubbins::GubbinsExperimentGuard);
	gubbins::remote::LiveWatches::declare_settings();
	gubbins::remote::PersonMarks::declare_settings();
}

} // namespace

/// Remote: the link by which a coding agent on the same machine reads this running game, open only where the one who
/// starts the game asks for it.
const gubbins::ModuleDefinition gubbins_module_remote{
	{ gubbins::GubbinsRemote::MODULE, REMOTE_NEEDS, true },
	&register_remote_classes,
	&gubbins::remote::RemoteLink::close,
	&gubbins::remote::RemoteLink::open_if_asked,
	&gubbins::remote::RemoteLink::starts_behind,
	&gubbins::remote::RemoteLink::stay_behind,
};
