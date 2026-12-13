#include <array>
#include <string_view>

#include <godot_cpp/core/class_db.hpp>

#include "core/module_definition.h"
#include "modules/redline/gubbins_board.h"
#include "modules/redline/gubbins_layout.h"
#include "modules/redline/gubbins_overlay.h"
#include "modules/redline/gubbins_panel_view.h"
#include "modules/redline/gubbins_pins.h"

namespace {

constexpr std::array<std::string_view, 1> REDLINE_NEEDS{ "core" };

void register_redline_classes() {
	GDREGISTER_CLASS(gubbins::GubbinsLayoutTab);
	GDREGISTER_CLASS(gubbins::GubbinsLayout);
	GDREGISTER_CLASS(gubbins::GubbinsPins);
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsBoard);
	GDREGISTER_CLASS(gubbins::GubbinsPanelView);
	GDREGISTER_CLASS(gubbins::GubbinsOverlay);
}

void unload_redline() {
	gubbins::GubbinsPins::free_shared();
}

} // namespace

/// Redline: the live panel and the compact overlay.
const gubbins::ModuleDefinition gubbins_module_redline{
	{ "redline", REDLINE_NEEDS, true },
	&register_redline_classes,
	&unload_redline,
};
