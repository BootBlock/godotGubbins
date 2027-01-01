#include "modules/remote/still_cover.h"

#include <utility>

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/theme_db.hpp>
#include <godot_cpp/classes/viewport_texture.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/gubbins_host.h"
#include "modules/remote/open_windows.h"

namespace gubbins::remote {

namespace {

/// Above each layer that a game can give a CanvasLayer in the editor, and above the windows that the engine draws inside
/// another one.
constexpr std::int32_t LAYER = 1 << 20;
constexpr std::int32_t FONT_SIZE = 20;
/// Between the text and the edge of its plate, and between the plate and the top of the window.
constexpr float MARGIN = 12.0F;
const godot::Color PLATE(0.05F, 0.05F, 0.05F, 1.0F);
const godot::Color TEXT(1.0F, 1.0F, 1.0F, 1.0F);

} // namespace

void StillCover::show(std::int64_t left_s) {
	hide();
	left_s_ = left_s;
	for (godot::Window *window : system_windows()) {
		add(*window);
	}
}

void StillCover::add(godot::Window &window) {
	const godot::Ref<godot::Image> image = window.get_texture()->get_image();
	if (image.is_null() || image->is_empty()) {
		// A window that has not drawn yet, or a game that draws nothing.
		return;
	}
	image->convert(godot::Image::FORMAT_RGBA8);
	if (window.is_using_hdr_2d()) {
		// The picture of such a window is linear, and the renderer takes a texture as sRGB.
		image->linear_to_srgb();
	}
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	Sheet sheet;
	sheet.window = godot::ObjectID(window.get_instance_id());
	sheet.viewport = window.get_viewport_rid();
	sheet.canvas = server->canvas_create();
	sheet.texture = godot::ImageTexture::create_from_image(image);
	// In the units of the game's own controls, which a project can stretch.
	sheet.size = window.get_visible_rect().size;
	server->viewport_attach_canvas(sheet.viewport, sheet.canvas);
	server->viewport_set_canvas_stacking(sheet.viewport, sheet.canvas, LAYER, 0);
	sheet.picture.create(sheet.canvas);
	server->canvas_item_add_texture_rect(sheet.picture.rid(), godot::Rect2(godot::Vector2(), sheet.size), sheet.texture->get_rid());
	sheet.line.create(sheet.picture.rid());
	if (font_.is_null()) {
		// Only with a sheet, because `hide` gives it back with the sheets.
		font_ = godot::ThemeDB::get_singleton()->get_fallback_font();
	}
	write(sheet);
	sheets_.push_back(std::move(sheet));
}

void StillCover::write(const Sheet &sheet) const {
	const godot::String text = GubbinsHost::get_installed()->translate_filled("Pitwall measures this game. {seconds} s left.", { { "seconds", left_s_ } });
	const godot::Vector2 size = font_->get_string_size(text, godot::HORIZONTAL_ALIGNMENT_LEFT, -1.0F, FONT_SIZE);
	const godot::Vector2 corner((sheet.size.x - size.x) / 2.0F, MARGIN * 2.0F);
	const godot::Vector2 margin(MARGIN, MARGIN);
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->canvas_item_clear(sheet.line.rid());
	server->canvas_item_add_rect(sheet.line.rid(), godot::Rect2(corner - margin, size + margin * 2.0F), PLATE);
	font_->draw_string(sheet.line.rid(), corner + godot::Vector2(0.0F, font_->get_ascent(FONT_SIZE)), text, godot::HORIZONTAL_ALIGNMENT_LEFT, -1.0F, FONT_SIZE, TEXT);
}

void StillCover::tell(std::int64_t left_s) {
	if (left_s == left_s_) {
		return;
	}
	left_s_ = left_s;
	for (const Sheet &sheet : sheets_) {
		write(sheet);
	}
}

void StillCover::hide() {
	if (sheets_.empty()) {
		// Also as the library ends, when the engine has no renderer any more.
		return;
	}
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	for (Sheet &sheet : sheets_) {
		if (godot::ObjectDB::get_instance(sheet.window) != nullptr) {
			server->viewport_remove_canvas(sheet.viewport, sheet.canvas);
		}
		sheet.line.reset();
		sheet.picture.reset();
		server->free_rid(sheet.canvas);
	}
	sheets_.clear();
	font_.unref();
}

} // namespace gubbins::remote
