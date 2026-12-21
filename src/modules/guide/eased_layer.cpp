#include "modules/guide/eased_layer.h"

#include <godot_cpp/classes/container.hpp>
#include <godot_cpp/classes/style_box.hpp>
#include <godot_cpp/classes/style_box_flat.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/node_path.hpp>

namespace gubbins {

namespace {

const char *const NORMAL_STYLE = "normal";
const char *const FONT_COLOUR = "font_color";

godot::Ref<godot::StyleBoxFlat> as_flat(const godot::Ref<godot::Resource> &resource) {
	return godot::Ref<godot::StyleBoxFlat>(godot::Object::cast_to<godot::StyleBoxFlat>(resource.ptr()));
}

} // namespace

godot::Panel *EasedLayer::build(godot::Control &parent, const godot::StringName &variation, const godot::String &name,
		bool behind) {
	layer_ = memnew(godot::Panel);
	layer_->set_name(name);
	layer_->set_theme_type_variation(variation);
	layer_->set_mouse_filter(godot::Control::MOUSE_FILTER_IGNORE);
	layer_->set_focus_mode(godot::Control::FOCUS_NONE);
	layer_->set_draw_behind_parent(behind);
	layer_->set_modulate(godot::Color(1.0f, 1.0f, 1.0f, 0.0f));
	if (godot::Object::cast_to<godot::Container>(&parent) == nullptr) {
		layer_->set_anchors_and_offsets_preset(godot::Control::PRESET_FULL_RECT);
	}
	parent.add_child(layer_);
	return layer_;
}

void EasedLayer::set_shown(bool shown, motion::Kind in, motion::Kind out, bool ease) {
	// Asked to land at once, it lands even when already so: a hide may come while the last change still eases.
	if (layer_ == nullptr || (shown == shown_ && ease)) {
		return;
	}
	shown_ = shown;
	const motion::Kind kind = shown ? in : out;
	const float alpha = shown ? 1.0f : 0.0f;
	godot::Ref<godot::Tween> tween;
	if (ease) {
		tween = motion::start(*layer_, tween_, kind, motion::Channel::FADE);
	} else {
		motion::stop(tween_);
	}
	if (tween.is_null()) {
		layer_->set_modulate(godot::Color(1.0f, 1.0f, 1.0f, alpha));
		return;
	}
	tween->tween_property(layer_, godot::NodePath("modulate:a"), alpha, motion::seconds(kind, motion::Channel::FADE));
}

void restyle_badge(godot::Label &badge, const godot::StringName &variation, const godot::Color &text, bool text_themed,
		godot::Ref<godot::Tween> &held, bool ease) {
	// What it shows now, part way through an earlier change or at rest.
	const godot::Ref<godot::StyleBoxFlat> shown = as_flat(badge.get_theme_stylebox(NORMAL_STYLE));
	const godot::Color shown_text = badge.get_theme_color(FONT_COLOUR);
	motion::stop(held);
	badge.remove_theme_stylebox_override(NORMAL_STYLE);
	badge.set_theme_type_variation(variation);
	if (text_themed) {
		badge.remove_theme_color_override(FONT_COLOUR);
	} else {
		badge.add_theme_color_override(FONT_COLOUR, text);
	}
	if (!ease || shown.is_null()) {
		return;
	}
	const godot::Ref<godot::StyleBoxFlat> target = as_flat(badge.get_theme_stylebox(NORMAL_STYLE));
	if (target.is_null()) {
		return;
	}
	const godot::Ref<godot::Tween> tween = motion::start(badge, held, motion::Kind::COLOUR, motion::Channel::FADE);
	if (tween.is_null()) {
		return;
	}
	const double seconds = motion::seconds(motion::Kind::COLOUR, motion::Channel::FADE);
	const godot::Color end_text = badge.get_theme_color(FONT_COLOUR);
	const godot::Ref<godot::StyleBoxFlat> easing = as_flat(target->duplicate());
	easing->set_bg_color(shown->get_bg_color());
	easing->set_border_color(shown->get_border_color());
	badge.add_theme_stylebox_override(NORMAL_STYLE, easing);
	badge.add_theme_color_override(FONT_COLOUR, shown_text);
	tween->set_parallel(true);
	tween->tween_property(easing.ptr(), godot::NodePath("bg_color"), target->get_bg_color(), seconds);
	tween->tween_property(easing.ptr(), godot::NodePath("border_color"), target->get_border_color(), seconds);
	tween->tween_property(&badge, godot::NodePath("theme_override_colors/font_color"), end_text, seconds);
	// At the end the theme styles the badge again; the copy goes with the override.
	tween->chain()->tween_callback(
			godot::Callable(&badge, "remove_theme_stylebox_override").bind(godot::StringName(NORMAL_STYLE)));
	if (text_themed) {
		tween->tween_callback(godot::Callable(&badge, "remove_theme_color_override").bind(godot::StringName(FONT_COLOUR)));
	}
}

} // namespace gubbins
