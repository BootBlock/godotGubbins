#include "modules/guide/gubbins_prompt_preview.h"

#include <cstdint>
#include <initializer_list>
#include <string_view>
#include <utility>

#include <godot_cpp/classes/grid_container.hpp>
#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2i.hpp>

#include "core/changed_signal.h"
#include "core/gubbins_modules.h"
#include "core/gubbins_ui_theme.h"
#include "core/logic/redactor.h"
#include "core/text.h"
#include "modules/guide/clipboard.h"
#include "modules/guide/eased_layer.h"
#include "modules/guide/guide_settings.h"

namespace gubbins {

namespace {

const char *const SIGNAL_COPIED = "copied";

/// What the preview calls each kind of redaction, in `logic::RedactionKind`'s order.
constexpr std::array<std::pair<logic::RedactionKind, std::string_view>, logic::REDACTION_KINDS> REDACTION_LABELS{ {
		{ logic::RedactionKind::PROJECT_PATH, "project paths" },
		{ logic::RedactionKind::USER_PATH, "user data paths" },
		{ logic::RedactionKind::OUTSIDE_PATH, "paths outside the project" },
		{ logic::RedactionKind::USER_NAME, "user names" },
		{ logic::RedactionKind::HOST_NAME, "host names" },
		{ logic::RedactionKind::EMAIL, "email addresses" },
		{ logic::RedactionKind::IP_ADDRESS, "IP addresses" },
		{ logic::RedactionKind::TOKEN, "tokens" },
} };

/// The size the dialog opens at, in pixels before the content scale.
constexpr int32_t OPEN_WIDTH = 760;
constexpr int32_t OPEN_HEIGHT = 600;
/// The smallest the text may be, so a short prompt still reads as a document.
constexpr float TEXT_MIN_WIDTH = 560.0f;
constexpr float TEXT_MIN_HEIGHT = 320.0f;
/// The thickness of the bar that shows how much of its cap the prompt fills.
constexpr float CAP_BAR_HEIGHT = 4.0f;
/// How large the content starts as the dialog opens, so it grows into place rather than from nothing.
constexpr float OPEN_SCALE = 0.97f;
/// The names of the summary's facts, in the order of its lines.
constexpr std::array<const char *, 3> FACT_NAMES{ "Size", "Redactions", "Cut" };

godot::String count_text(int64_t count) {
	return value_text(static_cast<double>(count), logic::ValueUnit::COUNT, 0);
}

} // namespace

void GubbinsPromptPreview::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("open", "evidence", "prompt"), &GubbinsPromptPreview::open);
	ClassDB::bind_method(D_METHOD("set_builder", "builder"), &GubbinsPromptPreview::set_builder);
	ClassDB::bind_method(D_METHOD("get_builder"), &GubbinsPromptPreview::get_builder);
	ClassDB::bind_method(D_METHOD("get_evidence"), &GubbinsPromptPreview::get_evidence);
	ClassDB::bind_method(D_METHOD("get_prompt"), &GubbinsPromptPreview::get_prompt);
	ClassDB::bind_method(D_METHOD("get_shown_text"), &GubbinsPromptPreview::get_shown_text);
	ClassDB::bind_method(D_METHOD("get_size_text"), &GubbinsPromptPreview::get_size_text);
	ClassDB::bind_method(D_METHOD("get_redaction_text"), &GubbinsPromptPreview::get_redaction_text);
	ClassDB::bind_method(D_METHOD("get_cut_text"), &GubbinsPromptPreview::get_cut_text);
	ClassDB::bind_method(D_METHOD("get_export_text"), &GubbinsPromptPreview::get_export_text);
	ClassDB::bind_method(D_METHOD("get_export_button"), &GubbinsPromptPreview::get_export_button);
	ClassDB::bind_method(D_METHOD("is_exporting"), &GubbinsPromptPreview::is_exporting);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "builder", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsPromptBuilder",
						 godot::PROPERTY_USAGE_NONE),
			"set_builder", "get_builder");
	ADD_SIGNAL(godot::MethodInfo(SIGNAL_COPIED, PropertyInfo(Variant::STRING, "text"),
			PropertyInfo(Variant::BOOL, "to_clipboard")));
}

void GubbinsPromptPreview::_notification(int p_what) {
	if (text_ == nullptr) {
		return;
	}
	switch (p_what) {
		case NOTIFICATION_THEME_CHANGED:
			// A theme that the game sets gives way to the suite's again, after the engine has finished handing it
			// down to the children (a theme set now would be undone for them).
			if (!theming_self_ && host_.is_valid() && is_visible() && !retheme_due_) {
				retheme_due_ = true;
				callable_mp(this, &GubbinsPromptPreview::retheme).call_deferred();
			}
			apply_text_font();
			break;
		case NOTIFICATION_VISIBILITY_CHANGED:
			// It listens to its host only while it is open.
			listen_to_changed(host_, callable_mp(this, &GubbinsPromptPreview::on_host_changed), is_visible());
			if (!is_visible()) {
				finish_open();
			}
			break;
		case NOTIFICATION_EXIT_TREE:
			listen_to_changed(host_, callable_mp(this, &GubbinsPromptPreview::on_host_changed), false);
			finish_open();
			break;
		case NOTIFICATION_TRANSLATION_CHANGED:
			retext();
			break;
		default:
			break;
	}
}

void GubbinsPromptPreview::ensure_built() {
	if (text_ != nullptr) {
		return;
	}
	// The texts are the host's translations already: the engine must not translate them again.
	set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	content_ = memnew(godot::VBoxContainer);
	content_->set_name("Content");
	// It grows into place from its centre as the dialog opens.
	content_->set_pivot_offset_ratio(godot::Vector2(0.5f, 0.5f));
	add_child(content_);
	// The facts of the prompt, grouped on a card: each after its name.
	godot::PanelContainer *card = memnew(godot::PanelContainer);
	card->set_name("Summary");
	card->set_theme_type_variation(GubbinsUiTheme::TYPE_CARD);
	content_->add_child(card);
	godot::GridContainer *facts = memnew(godot::GridContainer);
	facts->set_name("Facts");
	facts->set_columns(2);
	card->add_child(facts);
	size_ = memnew(godot::Label);
	size_->set_name("Size");
	redactions_ = memnew(godot::Label);
	redactions_->set_name("Redactions");
	cut_ = memnew(godot::Label);
	cut_->set_name("Cut");
	const std::array<godot::Label *, 3> values{ size_, redactions_, cut_ };
	for (std::size_t fact = 0; fact < values.size(); ++fact) {
		godot::Label *name = memnew(godot::Label);
		name->set_name(godot::String(FACT_NAMES[fact]) + "Name");
		name->set_theme_type_variation("HeaderSmall");
		name->set_v_size_flags(godot::Control::SIZE_SHRINK_BEGIN);
		facts->add_child(name);
		fact_names_[fact] = name;
		godot::Label *value = values[fact];
		value->set_autowrap_mode(godot::TextServer::AUTOWRAP_WORD_SMART);
		value->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
		facts->add_child(value);
		if (value == size_) {
			// Under the size, in the values' column.
			godot::Control *below_name = memnew(godot::Control);
			facts->add_child(below_name);
			cap_bar_ = memnew(godot::ProgressBar);
			cap_bar_->set_name("CapBar");
			cap_bar_->set_show_percentage(false);
			cap_bar_->set_custom_minimum_size(godot::Vector2(0.0f, CAP_BAR_HEIGHT));
			cap_bar_->set_mouse_filter(godot::Control::MOUSE_FILTER_IGNORE);
			facts->add_child(cap_bar_);
		}
	}
	text_ = memnew(godot::TextEdit);
	text_->set_name("Text");
	text_->set_editable(false);
	text_->set_line_wrapping_mode(godot::TextEdit::LINE_WRAPPING_BOUNDARY);
	text_->set_theme_type_variation(TEXT_VARIATION);
	text_->set_custom_minimum_size(godot::Vector2(TEXT_MIN_WIDTH, TEXT_MIN_HEIGHT));
	text_->set_v_size_flags(godot::Control::SIZE_EXPAND_FILL);
	content_->add_child(text_);
	godot::HBoxContainer *bundle = memnew(godot::HBoxContainer);
	content_->add_child(bundle);
	export_ = memnew(godot::Button);
	export_->set_name("Export");
	export_->connect("pressed", callable_mp(this, &GubbinsPromptPreview::on_export_pressed));
	bundle->add_child(export_);
	export_status_ = memnew(godot::Label);
	export_status_->set_name("ExportStatus");
	export_status_->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
	export_status_->set_autowrap_mode(godot::TextServer::AUTOWRAP_WORD_SMART);
	export_status_->set_v_size_flags(godot::Control::SIZE_SHRINK_CENTER);
	bundle->add_child(export_status_);
	// Copy is the dialog's one primary action.
	get_ok_button()->set_theme_type_variation(GubbinsUiTheme::TYPE_PRIMARY_BUTTON);
	connect("confirmed", callable_mp(this, &GubbinsPromptPreview::on_confirmed));
	apply_text_font();
}

void GubbinsPromptPreview::apply_theme() {
	theming_self_ = true;
	theme_.apply(*this, *host_.ptr());
	theming_self_ = false;
}

void GubbinsPromptPreview::retheme() {
	retheme_due_ = false;
	if (is_visible()) {
		apply_theme();
	}
}

void GubbinsPromptPreview::on_host_changed() {
	apply_theme();
	colours_ = host_->role_colours();
	retext();
}

void GubbinsPromptPreview::apply_text_font() {
	// A theme that styles the prompt's text keeps its font; otherwise the text is monospace, as code is.
	if (text_->has_theme_font("font", TEXT_VARIATION)) {
		text_->remove_theme_font_override("font");
		return;
	}
	if (monospace_.is_null()) {
		monospace_.instantiate();
		godot::PackedStringArray names;
		names.push_back("monospace");
		monospace_->set_font_names(names);
	}
	text_->add_theme_font_override("font", monospace_);
}

void GubbinsPromptPreview::open(const godot::Ref<GubbinsEvidence> &evidence, const godot::Ref<GubbinsPrompt> &prompt) {
	if (!GubbinsModules::is_active(GUIDE_MODULE) || evidence.is_null() || prompt.is_null()) {
		return;
	}
	ensure_built();
	evidence_ = evidence;
	prompt_ = prompt;
	// A bundle still being written for an earlier finding is no longer this dialog's business.
	exporting_ = godot::String();
	export_->set_disabled(false);
	rebind_changed(host_, GubbinsHost::get_installed(), callable_mp(this, &GubbinsPromptPreview::on_host_changed),
			is_visible());
	apply_theme();
	colours_ = host_->role_colours();
	retext();
	set_export_status(godot::String(), ROLE_TEXT_MUTED);
	show_prompt();
	popup_centered_clamped(godot::Vector2i(OPEN_WIDTH, OPEN_HEIGHT));
	ease_open();
	// The keyboard reaches the text at once; its focus ring shows only once the keyboard moves focus.
	text_->grab_focus(true);
}

void GubbinsPromptPreview::ease_open() {
	godot::Control *buttons = godot::Object::cast_to<godot::Control>(get_ok_button()->get_parent());
	const godot::Color clear(1.0f, 1.0f, 1.0f, 0.0f);
	const godot::Color opaque(1.0f, 1.0f, 1.0f, 1.0f);
	// A window of its own is opened by the system, which animates it as it does every window.
	const bool embedded = is_embedded();
	const godot::Ref<godot::Tween> fade = embedded ?
			motion::start(*content_, open_fade_, motion::Kind::OPEN, motion::Channel::FADE) :
			godot::Ref<godot::Tween>();
	const double fade_seconds = motion::seconds(motion::Kind::OPEN, motion::Channel::FADE);
	content_->set_modulate(fade.is_valid() ? clear : opaque);
	if (fade.is_valid()) {
		fade->tween_property(content_, godot::NodePath("modulate"), opaque, fade_seconds);
	}
	if (buttons != nullptr) {
		const godot::Ref<godot::Tween> buttons_fade = embedded ?
				motion::start(*buttons, buttons_fade_, motion::Kind::OPEN, motion::Channel::FADE) :
				godot::Ref<godot::Tween>();
		buttons->set_modulate(buttons_fade.is_valid() ? clear : opaque);
		if (buttons_fade.is_valid()) {
			buttons_fade->tween_property(buttons, godot::NodePath("modulate"), opaque, fade_seconds);
		}
	}
	const godot::Ref<godot::Tween> grow = embedded ?
			motion::start(*content_, open_scale_, motion::Kind::OPEN, motion::Channel::MOVE) :
			godot::Ref<godot::Tween>();
	content_->set_scale(grow.is_valid() ? godot::Vector2(OPEN_SCALE, OPEN_SCALE) : godot::Vector2(1.0f, 1.0f));
	if (grow.is_valid()) {
		grow->tween_property(content_, godot::NodePath("scale"), godot::Vector2(1.0f, 1.0f),
				motion::seconds(motion::Kind::OPEN, motion::Channel::MOVE));
	}
}

void GubbinsPromptPreview::finish_open() {
	motion::finish(open_fade_);
	motion::finish(open_scale_);
	motion::finish(buttons_fade_);
}

void GubbinsPromptPreview::retext() {
	if (host_.is_null()) {
		return;
	}
	set_title(host_->translate("Prompt for an agent"));
	get_ok_button()->set_text(host_->translate("Copy to clipboard"));
	get_cancel_button()->set_text(host_->translate("Close"));
	export_->set_text(host_->translate("Export the evidence bundle"));
	for (std::size_t fact = 0; fact < FACT_NAMES.size(); ++fact) {
		fact_names_[fact]->set_text(host_->translate(FACT_NAMES[fact]));
		fact_names_[fact]->add_theme_color_override("font_color", colours_[ROLE_TEXT_MUTED]);
	}
	for (godot::Label *line : { size_, redactions_, cut_ }) {
		line->add_theme_color_override("font_color", colours_[ROLE_TEXT]);
	}
	export_status_->add_theme_color_override("font_color", colours_[export_role_]);
	if (prompt_.is_valid()) {
		show_prompt();
	}
}

void GubbinsPromptPreview::show_prompt() {
	const GubbinsHost &host = *host_.ptr();
	text_->set_text(prompt_->get_text());
	text_->set_caret_line(0);
	text_->set_v_scroll(0.0);

	size_->set_text(host.translate_filled(
			"{characters} characters of a cap of {cap}, about {tokens} tokens (characters / 4).",
			{ { "characters", count_text(prompt_->get_character_count()) },
					{ "cap", count_text(prompt_->get_max_characters()) },
					{ "tokens", count_text(prompt_->get_token_estimate()) } }));

	cap_bar_->set_max(static_cast<double>(prompt_->get_max_characters()));
	cap_bar_->set_value(static_cast<double>(prompt_->get_character_count()));

	const godot::Dictionary counts = prompt_->get_redactions();
	godot::String redacted;
	for (const auto &[kind, label] : REDACTION_LABELS) {
		const int64_t count = counts.get(string_of(logic::redaction_kind_name(kind)), 0);
		if (count > 0) {
			redacted += (redacted.is_empty() ? godot::String() : godot::String(", ")) +
					host.translate(string_of(label)) + " " + count_text(count);
		}
	}
	redactions_->set_text(redacted.is_empty() ? host.translate("Nothing was redacted.") :
												host.translate("Redacted:") + " " + redacted + ".");

	// The labels as the prompt's own cut notice writes them, translated once, by the builder.
	const godot::PackedStringArray cut = prompt_->get_cut_labels();
	godot::String summary = cut.is_empty() ?
			host.translate("Nothing was cut.") :
			host.translate("Cut to fit the size cap:") + " " + godot::String(", ").join(cut) + ".";
	if (prompt_->is_truncated()) {
		summary += " " + host.translate("Still over the cap, it was cut short between blocks.");
	}
	cut_->set_text(summary);
}

void GubbinsPromptPreview::set_export_status(const godot::String &text, PaletteRole role) {
	export_role_ = role;
	export_status_->set_text(text);
	export_status_->add_theme_color_override("font_color", colours_[role]);
}

void GubbinsPromptPreview::on_confirmed() {
	if (prompt_.is_null()) {
		return;
	}
	// Exactly the text shown: the prompt the dialog holds, which is what its text box was given.
	const godot::String text = prompt_->get_text();
	emit_signal(SIGNAL_COPIED, text, copy_to_clipboard(text));
}

void GubbinsPromptPreview::on_export_pressed() {
	if (evidence_.is_null() || is_exporting()) {
		return;
	}
	if (writer_.is_null()) {
		writer_.instantiate();
		writer_->connect("written", callable_mp(this, &GubbinsPromptPreview::on_written));
	}
	exporting_ = writer_->write(evidence_);
	if (exporting_.is_empty()) {
		set_export_status(host_->translate("The evidence bundle could not be started."), ROLE_BAD);
		return;
	}
	export_->set_disabled(true);
	set_export_status(host_->translate("Writing the evidence bundle..."), ROLE_TEXT_MUTED);
}

void GubbinsPromptPreview::on_written(const godot::String &file_name, int64_t error) {
	if (file_name != exporting_) {
		return;
	}
	exporting_ = godot::String();
	export_->set_disabled(false);
	if (error != godot::OK) {
		// The prompt must not name a file that is not there.
		evidence_->set_evidence_file(godot::String());
		set_export_status(host_->translate("The evidence bundle could not be written:") + " " +
						godot::UtilityFunctions::error_string(error),
				ROLE_BAD);
		return;
	}
	godot::Ref<GubbinsPromptBuilder> builder = builder_;
	if (builder.is_null()) {
		builder.instantiate();
		builder_ = builder;
	}
	const godot::Ref<GubbinsPrompt> rebuilt = builder->build(evidence_);
	if (rebuilt.is_valid()) {
		prompt_ = rebuilt;
		show_prompt();
	}
	set_export_status(host_->translate_filled("Exported {file} to {folder}; the prompt names it.",
							  { { "file", file_name }, { "folder", GubbinsEvidenceWriter::FOLDER } }),
			ROLE_GOOD);
}

godot::String GubbinsPromptPreview::get_shown_text() const {
	return text_ != nullptr ? text_->get_text() : godot::String();
}

godot::String GubbinsPromptPreview::get_size_text() const {
	return size_ != nullptr ? size_->get_text() : godot::String();
}

godot::String GubbinsPromptPreview::get_redaction_text() const {
	return redactions_ != nullptr ? redactions_->get_text() : godot::String();
}

godot::String GubbinsPromptPreview::get_cut_text() const {
	return cut_ != nullptr ? cut_->get_text() : godot::String();
}

godot::String GubbinsPromptPreview::get_export_text() const {
	return export_status_ != nullptr ? export_status_->get_text() : godot::String();
}

godot::Button *GubbinsPromptPreview::get_export_button() {
	ensure_built();
	return export_;
}

} // namespace gubbins
