#include "modules/remote/notice_card.h"

#include <algorithm>
#include <cstddef>
#include <utility>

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
#include <godot_cpp/variant/transform2d.hpp>

#include "core/gubbins_host.h"
#include "core/running_tree.h"
#include "modules/remote/headless_view.h"

namespace gubbins::remote {

namespace {

// In pixels of the screen at a scale of 1.
constexpr float MOST_WIDTH = 420.0F;
constexpr float FROM_TOP = 12.0F;
constexpr float BETWEEN_CARDS = 6.0F;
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
constexpr float LEAST_STRETCH = 0.01F;

/// Those that are shown, the oldest first.
std::vector<NoticeCard *> &shown_cards() {
	static std::vector<NoticeCard *> cards;
	return cards;
}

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

float stretch_of(const godot::Vector2 &stretch) {
	return std::max(stretch.x, LEAST_STRETCH);
}

} // namespace

NoticeCard::NoticeCard() {
	// So that the list is made before the first card and goes after the last one.
	shown_cards();
}

void NoticeCard::show(Text text) {
	text_ = std::move(text);
	if (!canvas_.has_value()) {
		const godot::SceneTree *tree = running_tree();
		if (tree == nullptr || tree->get_root() == nullptr || HeadlessView::size().has_value()) {
			return;
		}
		canvas_.emplace(*tree->get_root());
		card_.create(canvas_->rid());
		shown_cards().push_back(this);
	}
	written_.reset();
	fit();
}

void NoticeCard::fit() {
	const std::optional<Look> now = look();
	if (now.has_value() && written_ != now) {
		write(*now);
		written_ = now;
		arrange();
	}
}

void NoticeCard::hide() {
	card_.reset();
	canvas_.reset();
	written_.reset();
	if (std::erase(shown_cards(), this) > 0) {
		arrange();
	}
}

std::optional<NoticeCard::Look> NoticeCard::look() const {
	const godot::Window *window = canvas_.has_value() ? canvas_->window() : nullptr;
	if (window == nullptr) {
		return std::nullopt;
	}
	const godot::Ref<godot::Theme> theme = GubbinsHost::get_installed()->suite_theme();
	return Look{ window->get_visible_rect().size, window->get_stretch_transform().get_scale(), theme.is_valid() ? theme->get_instance_id() : 0 };
}

void NoticeCard::write(const Look &look) {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	const godot::Ref<godot::Theme> theme = host->suite_theme();
	godot::Ref<godot::Font> font = theme.is_valid() ? theme->get_default_font() : godot::Ref<godot::Font>();
	if (font.is_null()) {
		font = godot::ThemeDB::get_singleton()->get_fallback_font();
	}
	const auto colours = host->role_colours();

	std::vector<Line> lines;
	lines.push_back(make_line(text_.title, font, TITLE_SIZE, colours[ROLE_TEXT]));
	for (const godot::String &line : text_.lines) {
		lines.push_back(make_line(line, font, LINE_SIZE, colours[ROLE_TEXT]));
	}
	if (!text_.note.is_empty()) {
		lines.push_back(make_line(text_.note, font, LINE_SIZE, colours[ROLE_TEXT_MUTED]));
	}

	// The card has the same size on the screen however the project stretches its window.
	const float stretch = stretch_of(look.stretch);
	const godot::DisplayServer *display = godot::DisplayServer::get_singleton();
	pixels_ = std::max(1.0F, display->screen_get_scale(display->window_get_current_screen())) * std::clamp(look.view.x * stretch / WHOLE_WIDTH, LEAST_SCALE, 1.0F);
	const float scale = pixels_ / stretch;
	const float most_width = std::min(MOST_WIDTH, look.view.x / scale * MOST_SHARE) - PAD_X * 2.0F - BAR_WIDTH - BAR_GAP;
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
	size_ = size * pixels_;
	server->canvas_item_clear(item);
	if (theme.is_valid()) {
		theme->get_stylebox("panel", "TooltipPanel")->draw(item, godot::Rect2(godot::Vector2(), size));
	} else {
		server->canvas_item_add_rect(item, godot::Rect2(godot::Vector2(), size), colours[ROLE_BACKGROUND]);
	}
	server->canvas_item_add_rect(item, godot::Rect2(godot::Vector2(PAD_X, PAD_Y), godot::Vector2(BAR_WIDTH, content.y)), colours[ROLE_ACCENT]);
	godot::Vector2 at(PAD_X + BAR_WIDTH + BAR_GAP, PAD_Y);
	for (const Line &line : lines) {
		line.text->draw(item, at, line.colour, pixels_);
		at.y += line.text->get_size().y + LINE_GAP;
	}
}

void NoticeCard::arrange() {
	float top = 0.0F;
	for (NoticeCard *card : shown_cards()) {
		if (!card->written_.has_value()) {
			continue;
		}
		const float stretch = stretch_of(card->written_->stretch);
		const float scale = card->pixels_ / stretch;
		top += (top == 0.0F ? FROM_TOP : BETWEEN_CARDS) * card->pixels_;
		// On whole pixels of the window, where its letters are sharp.
		const godot::Vector2 corner((card->written_->view.x * stretch - card->size_.x) / 2.0F, top);
		godot::RenderingServer::get_singleton()->canvas_item_set_transform(card->card_.rid(), godot::Transform2D(0.0F, godot::Vector2(scale, scale), 0.0F, corner.round() / stretch));
		top += card->size_.y;
	}
}

} // namespace gubbins::remote
