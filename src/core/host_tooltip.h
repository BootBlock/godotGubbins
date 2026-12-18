#pragma once

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/gubbins_host.h"

namespace gubbins {

/// A view's tooltip through the game's host (`GubbinsHost.show_tooltip`), else left to Godot's own: the one step every
/// view takes. It keeps the host that shows its tooltip, so the tooltip it hides is that host's, whatever host the view
/// reads meanwhile.
class HostTooltip {
public:
	/// Hides the tooltip it shows, if any, then asks `host` to show `text` beside `rect` (in the viewport's
	/// coordinates): true where the host shows it, false where the view leaves `text` to Godot's own tooltip.
	bool show(const godot::Ref<GubbinsHost> &host, const godot::String &text, const godot::Rect2 &rect) {
		hide();
		if (host.is_valid() && host->show_tooltip(text, rect)) {
			shown_by_ = host;
		}
		return shown_by_.is_valid();
	}

	/// Hides the tooltip the host shows for it, if any.
	void hide() {
		if (shown_by_.is_valid()) {
			const godot::Ref<GubbinsHost> host = shown_by_;
			shown_by_.unref();
			host->hide_tooltip();
		}
	}

	/// Whether the host shows its tooltip (so Godot's own must show none).
	bool is_host_shown() const { return shown_by_.is_valid(); }

private:
	godot::Ref<GubbinsHost> shown_by_;
};

} // namespace gubbins
