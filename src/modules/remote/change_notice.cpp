#include "modules/remote/change_notice.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/style_box.hpp>
#include <godot_cpp/classes/text_line.hpp>
#include <godot_cpp/classes/theme.hpp>
#include <godot_cpp/classes/theme_db.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/transform2d.hpp>

#include "core/gubbins_host.h"
#include "core/running_tree.h"
#include "modules/remote/logic/node_text.h"

namespace gubbins::remote {

namespace {

// In pixels of the screen at a scale of 1.
constexpr float MOST_WIDTH = 420.0F;
constexpr float FROM_TOP = 12.0F;
constexpr float PAD_X = 14.0F;
constexpr float PAD_Y = 10.0F;
constexpr float LINE_GAP = 3.0F;
/// The bar before the title, and its gap to it.
constexpr float BAR_WIDTH = 3.0F;
constexpr float BAR_GAP = 8.0F;
constexpr std::int32_t TITLE_SIZE = 14;
constexpr std::int32_t LINE_SIZE = 12;

/// A window narrower than this gets a smaller card, down to the scale at which its text can still be read.
constexpr float WHOLE_WIDTH = 640.0F;
constexpr float LEAST_SCALE = 0.75F;
/// How much of the width of a narrow window it takes at most.
constexpr float MOST_SHARE = 0.9F;

/// The most changes that it names.
constexpr std::size_t MOST_NAMED = 3;
constexpr std::int64_t SECONDS_A_MINUTE = 60;

struct Line {
	godot::Ref<godot::TextLine> text;
	godot::Color colour;
};

Line make_line(const godot::String &text, const godot::Ref<godot::Font> &font, std::int32_t size, const godot::Color &colour) {
	godot::Ref<godot::TextLine> line;
	line.instantiate();
	line->set_text_overrun_behavior(godot::TextServer::OVERRUN_TRIM_ELLIPSIS);
	line->add_string(text, font, size);
	return { line, colour };
}

} // namespace

void ChangeNotice::show(const std::vector<std::string> &lines, std::int64_t left_s) {
	hide();
	const godot::SceneTree *tree = running_tree();
	if (tree == nullptr || tree->get_root() == nullptr || godot::DisplayServer::get_singleton()->get_name() == godot::String("headless")) {
		return;
	}
	lines_ = lines;
	canvas_.emplace(*tree->get_root());
	card_.create(canvas_->rid());
	tell(left_s);
}

void ChangeNotice::tell(std::int64_t left_s) {
	const godot::Window *window = canvas_.has_value() ? canvas_->window() : nullptr;
	if (window == nullptr) {
		return;
	}
	// Minutes until the last one, so that the card is still beside the game.
	const bool is_minutes = left_s > SECONDS_A_MINUTE;
	const Written next{ is_minutes ? (left_s + SECONDS_A_MINUTE - 1) / SECONDS_A_MINUTE : left_s, is_minutes, window->get_visible_rect().size, window->get_stretch_transform().get_scale() };
	if (written_ != next) {
		write(next);
		written_ = next;
	}
}

void ChangeNotice::write(const Written &next) {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	const godot::Ref<godot::Theme> theme = host->suite_theme();
	godot::Ref<godot::Font> font = theme.is_valid() ? theme->get_default_font() : godot::Ref<godot::Font>();
	if (font.is_null()) {
		font = godot::ThemeDB::get_singleton()->get_fallback_font();
	}
	const auto colours = host->role_colours();

	std::vector<Line> lines;
	lines.push_back(make_line(host->translate("Pitwall changed this game"), font, TITLE_SIZE, colours[ROLE_TEXT]));
	for (std::size_t index = 0; index < std::min(lines_.size(), MOST_NAMED); ++index) {
		// The person at the game may read each string of it, so none is cleaned.
		const std::string text = finish_strings(lines_[index], [](std::string &, std::size_t) {});
		lines.push_back(make_line(godot::String::utf8(text.c_str(), static_cast<std::int64_t>(text.size())), font, LINE_SIZE, colours[ROLE_TEXT]));
	}
	if (lines_.size() > MOST_NAMED) {
		lines.push_back(make_line(host->translate_filled("More changes: {count}", { { "count", static_cast<std::int64_t>(lines_.size() - MOST_NAMED) } }), font, LINE_SIZE, colours[ROLE_TEXT]));
	}
	lines.push_back(make_line(next.is_minutes ? host->translate_filled("The game gets its own values back in less than {minutes} min.", { { "minutes", next.left } }) :
												host->translate_filled("The game gets its own values back in {seconds} s.", { { "seconds", next.left } }),
			font, LINE_SIZE, colours[ROLE_TEXT_MUTED]));

	// The card has the same size on the screen however the project stretches its window.
	const float stretch = std::max(next.stretch.x, 0.01F);
	const godot::DisplayServer *display = godot::DisplayServer::get_singleton();
	const float pixels = std::max(1.0F, display->screen_get_scale(display->window_get_current_screen())) * std::clamp(next.view.x * stretch / WHOLE_WIDTH, LEAST_SCALE, 1.0F);
	const float scale = pixels / stretch;
	const float most_width = std::min(MOST_WIDTH, next.view.x / scale * MOST_SHARE) - PAD_X * 2.0F - BAR_WIDTH - BAR_GAP;
	godot::Vector2 content;
	for (const Line &line : lines) {
		if (line.text->get_size().x > most_width) {
			line.text->set_width(most_width);
		}
		const godot::Vector2 size = line.text->get_size();
		content.x = std::max(content.x, std::min(size.x, most_width));
		content.y += size.y + LINE_GAP;
	}
	content.y -= LINE_GAP;

	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	const godot::RID &item = card_.rid();
	const godot::Vector2 size(content.x + PAD_X * 2.0F + BAR_WIDTH + BAR_GAP, content.y + PAD_Y * 2.0F);
	server->canvas_item_clear(item);
	// On whole pixels of the window, where its letters are sharp.
	const godot::Vector2 corner((((next.view.x - size.x * scale) / 2.0F) * stretch), FROM_TOP * pixels);
	server->canvas_item_set_transform(item, godot::Transform2D(0.0F, godot::Vector2(scale, scale), 0.0F, corner.round() / stretch));
	if (theme.is_valid()) {
		theme->get_stylebox("panel", "TooltipPanel")->draw(item, godot::Rect2(godot::Vector2(), size));
	} else {
		server->canvas_item_add_rect(item, godot::Rect2(godot::Vector2(), size), colours[ROLE_BACKGROUND]);
	}
	server->canvas_item_add_rect(item, godot::Rect2(godot::Vector2(PAD_X, PAD_Y), godot::Vector2(BAR_WIDTH, content.y)), colours[ROLE_ACCENT]);
	godot::Vector2 at(PAD_X + BAR_WIDTH + BAR_GAP, PAD_Y);
	for (const Line &line : lines) {
		line.text->draw(item, at, line.colour, pixels);
		at.y += line.text->get_size().y + LINE_GAP;
	}
}

void ChangeNotice::hide() {
	card_.reset();
	canvas_.reset();
	written_.reset();
	lines_.clear();
}

} // namespace gubbins::remote
