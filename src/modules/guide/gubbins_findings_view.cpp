#include "modules/guide/gubbins_findings_view.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>

#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/scroll_container.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/classes/v_split_container.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/rect2.hpp>

#include "core/changed_signal.h"
#include "core/gubbins_modules.h"
#include "core/gubbins_ui_theme.h"
#include "core/logic/value_format.h"
#include "core/project_setting.h"
#include "core/text.h"
#include "modules/diagnose/logic/rule_engine.h"
#include "modules/guide/clipboard.h"
#include "modules/guide/gubbins_evidence.h"
#include "modules/guide/gubbins_prompt_preview.h"
#include "modules/guide/guidance_text.h"
#include "modules/guide/guide_settings.h"

namespace gubbins {

namespace {

const char *const SIGNAL_COPIED = "prompt_copied";
const char *const SIGNALS_OF_A_FINDING[] = { "finding_raised", "finding_resolved", "finding_verified" };
const char *const SIGNAL_COSTS = "costs_changed";

/// What joins the parts of a metadata line.
const char32_t *const META_SEPARATOR = U"  \u00b7  ";

/// The view's spacing, in pixels.
constexpr float PADDING = 8.0f;
/// The theme type whose `panel` style box draws the view's background and sets the space inside its edge.
constexpr const char *TYPE_NAME = "GubbinsFindingsView";
/// The least height of the list and of the guidance, so neither closes up in a short view.
constexpr float PANE_MIN_HEIGHT = 96.0f;
/// The precision a cost is shown with.
constexpr int COST_PRECISION = 2;
/// The precision a value of evidence that is not whole is shown with.
constexpr int EVIDENCE_PRECISION = 3;

/// Each section of the guidance shown: its heading, in `Detail::headings` order.
enum Section : std::uint8_t { SECTION_MEANING, SECTION_CAUSES, SECTION_CHECKS, SECTION_FIXES, SECTION_VERIFY };
constexpr std::array<const char *, 5> SECTION_HEADINGS{ "What it means", "Likely causes", "Check first",
	"Fixes and their trade-offs", "Verify the fix" };

godot::Label *new_label(const godot::String &name) {
	godot::Label *label = memnew(godot::Label);
	label->set_name(name);
	return label;
}

godot::Label *new_text(const godot::String &name) {
	godot::Label *label = new_label(name);
	label->set_autowrap_mode(godot::TextServer::AUTOWRAP_WORD_SMART);
	label->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
	return label;
}

godot::ScrollContainer *new_pane(const godot::String &name) {
	godot::ScrollContainer *pane = memnew(godot::ScrollContainer);
	pane->set_name(name);
	pane->set_horizontal_scroll_mode(godot::ScrollContainer::SCROLL_MODE_DISABLED);
	pane->set_v_size_flags(godot::Control::SIZE_EXPAND_FILL);
	pane->set_custom_minimum_size(godot::Vector2(0.0f, PANE_MIN_HEIGHT));
	return pane;
}

godot::VBoxContainer *new_column(const godot::String &name) {
	godot::VBoxContainer *column = memnew(godot::VBoxContainer);
	column->set_name(name);
	column->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
	return column;
}

/// The palette role of a finding's severity.
PaletteRole severity_role(GubbinsRule::Severity severity) {
	switch (severity) {
		case GubbinsRule::SEVERITY_CRITICAL:
			return ROLE_BAD;
		case GubbinsRule::SEVERITY_WARNING:
			return ROLE_WARNING;
		case GubbinsRule::SEVERITY_INFO:
			break;
	}
	return ROLE_TEXT_MUTED;
}

/// A value of a finding's evidence as the detail shows it: a number as the panel writes one, anything else as text.
godot::String evidence_text(const godot::Variant &value) {
	switch (value.get_type()) {
		case godot::Variant::INT:
			return value_text(static_cast<double>(static_cast<int64_t>(value)), logic::ValueUnit::COUNT, 0);
		case godot::Variant::FLOAT:
			return value_text(static_cast<double>(value), logic::ValueUnit::NONE, EVIDENCE_PRECISION);
		default:
			return value.stringify();
	}
}

void colour_button(godot::Button &button, const godot::Color &text, const godot::Color &chosen) {
	for (const char *name : { "font_color", "font_hover_color", "font_focus_color" }) {
		button.add_theme_color_override(name, text);
	}
	for (const char *name : { "font_pressed_color", "font_hover_pressed_color" }) {
		button.add_theme_color_override(name, chosen);
	}
}

} // namespace

void GubbinsFindingsView::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_diagnosis", "diagnosis"), &GubbinsFindingsView::set_diagnosis);
	ClassDB::bind_method(D_METHOD("get_diagnosis"), &GubbinsFindingsView::get_diagnosis);
	ClassDB::bind_method(D_METHOD("get_shown_diagnosis"), &GubbinsFindingsView::get_shown_diagnosis);
	ClassDB::bind_method(D_METHOD("set_guidebook", "guidebook"), &GubbinsFindingsView::set_guidebook);
	ClassDB::bind_method(D_METHOD("get_guidebook"), &GubbinsFindingsView::get_guidebook);
	ClassDB::bind_method(D_METHOD("set_show_background", "show"), &GubbinsFindingsView::set_show_background);
	ClassDB::bind_method(D_METHOD("get_show_background"), &GubbinsFindingsView::get_show_background);
	ClassDB::bind_method(D_METHOD("is_active"), &GubbinsFindingsView::is_active);
	ClassDB::bind_method(D_METHOD("get_refresh_count"), &GubbinsFindingsView::get_refresh_count);
	ClassDB::bind_method(D_METHOD("get_pool_size"), &GubbinsFindingsView::get_pool_size);
	ClassDB::bind_method(D_METHOD("get_shown_findings"), &GubbinsFindingsView::get_shown_findings);
	ClassDB::bind_method(D_METHOD("select_finding", "finding"), &GubbinsFindingsView::select_finding);
	ClassDB::bind_method(D_METHOD("get_selected_finding"), &GubbinsFindingsView::get_selected_finding);
	ClassDB::bind_method(D_METHOD("get_shown_guidance"), &GubbinsFindingsView::get_shown_guidance);
	ClassDB::bind_method(D_METHOD("copy_prompt", "finding"), &GubbinsFindingsView::copy_prompt);
	ClassDB::bind_method(D_METHOD("get_preview"), &GubbinsFindingsView::get_preview);
	ClassDB::bind_method(D_METHOD("get_status"), &GubbinsFindingsView::get_status);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "diagnosis", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsDiagnosis",
						 godot::PROPERTY_USAGE_NONE),
			"set_diagnosis", "get_diagnosis");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "guidebook", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsGuidebook",
						 godot::PROPERTY_USAGE_NONE),
			"set_guidebook", "get_guidebook");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_background"), "set_show_background", "get_show_background");

	ADD_SIGNAL(godot::MethodInfo(SIGNAL_COPIED,
			PropertyInfo(Variant::OBJECT, "finding", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsFinding"),
			PropertyInfo(Variant::STRING, "text"), PropertyInfo(Variant::BOOL, "to_clipboard"),
			PropertyInfo(Variant::BOOL, "previewed")));
}

GubbinsFindingsView::GubbinsFindingsView() {
	module_on_ = GubbinsModules::is_active(GUIDE_MODULE);
	set_clip_contents(true);
}

GubbinsFindingsView::~GubbinsFindingsView() {
	if (holding_ && shown_.is_valid()) {
		shown_->release();
	}
}

void GubbinsFindingsView::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE:
		case NOTIFICATION_VISIBILITY_CHANGED:
			update_activity();
			break;
		case NOTIFICATION_EXIT_TREE:
			update_activity(true);
			break;
		case NOTIFICATION_THEME_CHANGED:
			// A theme the game set and then cleared gives way to the host's again, after the engine has finished
			// handing the cleared theme down to the children (a theme set now would be undone for them).
			if (!theming_self_ && active_ && host_.is_valid() && !retheme_due_) {
				retheme_due_ = true;
				callable_mp(this, &GubbinsFindingsView::retheme).call_deferred();
			}
			share_theme();
			[[fallthrough]];
		case NOTIFICATION_TRANSLATION_CHANGED:
			// While it starts (its controls made, its host not yet read), `start` rewords it itself; while it gives
			// itself the host's theme, the giver rewords it once, after.
			if (theming_self_) {
				reword_due_ = true;
			} else if (active_ && host_.is_valid()) {
				reword();
			} else {
				reword_due_ = true;
			}
			break;
		case NOTIFICATION_DRAW:
			if (show_background_ && content_ != nullptr) {
				if (frame_.is_valid()) {
					draw_style_box(frame_, godot::Rect2(godot::Vector2(), get_size()));
				} else {
					draw_rect(godot::Rect2(godot::Vector2(), get_size()), colours_[ROLE_BACKGROUND]);
				}
			}
			break;
		default:
			break;
	}
}

void GubbinsFindingsView::update_activity(bool leaving) {
	const bool should = module_on_ && !leaving && is_inside_tree() && is_visible_in_tree();
	if (should == active_) {
		return;
	}
	active_ = should;
	if (active_) {
		start();
	} else {
		stop();
	}
}

void GubbinsFindingsView::start() {
	if (content_ == nullptr) {
		build();
	}
	// The host it reads, listened to only while shown; a host changed while hidden is read now.
	if (rebind_changed(host_, GubbinsHost::get_installed(), callable_mp(this, &GubbinsFindingsView::on_host_changed),
				true)) {
		reword_due_ = true;
	}
	apply_theme();
	if (reword_due_) {
		reword();
	}
	godot::Ref<GubbinsDiagnosis> diagnosis = diagnosis_;
	if (diagnosis.is_null()) {
		if (own_.is_null()) {
			own_.instantiate();
		}
		diagnosis = own_;
	}
	if (diagnosis != shown_) {
		// Another diagnosis's findings are not this one's.
		listed_.clear();
		shown_ = diagnosis;
	}
	for (const char *signal : SIGNALS_OF_A_FINDING) {
		shown_->connect(signal, callable_mp(this, &GubbinsFindingsView::on_finding));
	}
	shown_->connect(SIGNAL_COSTS, callable_mp(this, &GubbinsFindingsView::on_costs_changed));
	holding_ = shown_->acquire();
	resync();
}

void GubbinsFindingsView::stop() {
	if (shown_.is_valid()) {
		for (const char *signal : SIGNALS_OF_A_FINDING) {
			shown_->disconnect(signal, callable_mp(this, &GubbinsFindingsView::on_finding));
		}
		shown_->disconnect(SIGNAL_COSTS, callable_mp(this, &GubbinsFindingsView::on_costs_changed));
		if (holding_) {
			shown_->release();
		}
	}
	holding_ = false;
	listen_to_changed(host_, callable_mp(this, &GubbinsFindingsView::on_host_changed), false);
	tooltip_.hide();
}

void GubbinsFindingsView::build() {
	// The texts are the host's translations already: the engine must not translate them again.
	set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	select_group_.instantiate();
	builder_.instantiate();
	builder_->set_guidebook(guidebook_);

	content_ = new_column("Content");
	content_->set_anchors_preset(PRESET_FULL_RECT);
	place_content();
	content_->connect("minimum_size_changed", callable_mp(this, &GubbinsFindingsView::on_content_resized));
	add_child(content_, false, INTERNAL_MODE_FRONT);

	status_ = new_text("Status");
	status_->hide();
	content_->add_child(status_);

	godot::VSplitContainer *split = memnew(godot::VSplitContainer);
	split->set_name("Split");
	split->set_v_size_flags(SIZE_EXPAND_FILL);
	content_->add_child(split);

	godot::ScrollContainer *list_pane = new_pane("List");
	split->add_child(list_pane);
	list_ = new_column("Rows");
	list_pane->add_child(list_);
	empty_ = new_text("Empty");
	list_->add_child(empty_);

	godot::ScrollContainer *detail_pane = new_pane("Guidance");
	split->add_child(detail_pane);
	godot::VBoxContainer *detail = new_column("Detail");
	detail_pane->add_child(detail);
	detail_.hint = new_text("Hint");
	detail->add_child(detail_.hint);
	detail_.body = new_column("Body");
	detail_.body->hide();
	detail->add_child(detail_.body);
	detail_.title = new_text("Title");
	detail_.title->set_theme_type_variation("HeaderMedium");
	detail_.body->add_child(detail_.title);
	detail_.meta = new_text("Meta");
	detail_.meta->set_theme_type_variation(GubbinsUiTheme::TYPE_META);
	detail_.body->add_child(detail_.meta);
	static_assert(SECTION_HEADINGS.size() == SECTIONS);
	for (std::size_t section = 0; section < SECTION_HEADINGS.size(); ++section) {
		if (section == SECTION_VERIFY) {
			// The documentation comes before how the fix is verified, as in the prompt.
			detail_.links_heading = new_label("LinksHeading");
			detail_.links_heading->set_theme_type_variation("HeaderSmall");
			detail_.body->add_child(detail_.links_heading);
			detail_.links = new_column("Links");
			detail_.body->add_child(detail_.links);
		}
		if (section == SECTION_FIXES) {
			// What the rule saw comes before what to do about it.
			detail_.evidence_heading = new_label("EvidenceHeading");
			detail_.evidence_heading->set_theme_type_variation("HeaderSmall");
			detail_.body->add_child(detail_.evidence_heading);
			detail_.evidence = new_text("Evidence");
			detail_.evidence->set_theme_type_variation(GubbinsUiTheme::TYPE_NUMBER);
			detail_.body->add_child(detail_.evidence);
		}
		const godot::String number = godot::String::num_int64(static_cast<int64_t>(section));
		godot::Label *heading = new_label("Heading" + number);
		heading->set_theme_type_variation("HeaderSmall");
		detail_.body->add_child(heading);
		detail_.headings[section] = heading;
		detail_.texts[section] = new_text("Text" + number);
		detail_.body->add_child(detail_.texts[section]);
	}
}

bool GubbinsFindingsView::apply_theme() {
	theming_self_ = true;
	const bool changed = theme_.apply(*this, *host_.ptr());
	theming_self_ = false;
	return changed;
}

void GubbinsFindingsView::retheme() {
	retheme_due_ = false;
	if (active_ && apply_theme()) {
		share_theme();
		reword();
	}
}

void GubbinsFindingsView::share_theme() {
	if (preview_ != nullptr) {
		preview_->set_theme_inherited(theme_.overridden(*this, *GubbinsHost::get_installed().ptr()));
	}
}

GubbinsFindingsView::Row &GubbinsFindingsView::add_row() {
	const int64_t index = static_cast<int64_t>(rows_.size());
	Row &row = rows_.emplace_back();
	row.box = memnew(godot::PanelContainer);
	row.box->set_name(godot::String("Row") + godot::String::num_int64(index));
	row.box->set_theme_type_variation(GubbinsUiTheme::TYPE_ROW);
	list_->add_child(row.box);
	godot::VBoxContainer *body = new_column("Body");
	row.box->add_child(body);
	godot::HBoxContainer *line = memnew(godot::HBoxContainer);
	line->set_name("Line");
	body->add_child(line);
	row.severity = new_label("Severity");
	row.severity->set_v_size_flags(SIZE_SHRINK_CENTER);
	line->add_child(row.severity);
	row.select = memnew(godot::Button);
	row.select->set_name("Select");
	row.select->set_toggle_mode(true);
	row.select->set_button_group(select_group_);
	row.select->set_flat(true);
	row.select->set_text_alignment(godot::HORIZONTAL_ALIGNMENT_LEFT);
	row.select->set_text_overrun_behavior(godot::TextServer::OVERRUN_TRIM_ELLIPSIS);
	row.select->set_h_size_flags(SIZE_EXPAND_FILL);
	row.select->connect("pressed", callable_mp(this, &GubbinsFindingsView::on_select_pressed).bind(index));
	row.select->connect("mouse_entered",
			callable_mp(this, &GubbinsFindingsView::on_hover).bind(index, static_cast<int64_t>(HOVER_SELECT)));
	row.select->connect("mouse_exited", callable_mp(this, &GubbinsFindingsView::on_unhover));
	line->add_child(row.select);
	row.cost = new_label("Cost");
	row.cost->set_horizontal_alignment(godot::HORIZONTAL_ALIGNMENT_RIGHT);
	row.cost->set_theme_type_variation(GubbinsUiTheme::TYPE_NUMBER);
	line->add_child(row.cost);
	row.state = new_label("State");
	row.state->set_v_size_flags(SIZE_SHRINK_CENTER);
	line->add_child(row.state);
	row.copy = memnew(godot::Button);
	row.copy->set_name("Copy");
	row.copy->connect("pressed", callable_mp(this, &GubbinsFindingsView::on_copy_pressed).bind(index));
	row.copy->connect("mouse_entered",
			callable_mp(this, &GubbinsFindingsView::on_hover).bind(index, static_cast<int64_t>(HOVER_COPY)));
	row.copy->connect("mouse_exited", callable_mp(this, &GubbinsFindingsView::on_unhover));
	row.copy->set_v_size_flags(SIZE_SHRINK_CENTER);
	row.meta = new_text("Meta");
	row.meta->set_theme_type_variation(GubbinsUiTheme::TYPE_META);
	// The title line keeps its width for the title; the metadata wraps beside the Copy button below it.
	godot::HBoxContainer *footer = memnew(godot::HBoxContainer);
	footer->set_name("Footer");
	body->add_child(footer);
	footer->add_child(row.meta);
	footer->add_child(row.copy);
	return row;
}

void GubbinsFindingsView::place_content() {
	frame_ = has_theme_stylebox("panel", TYPE_NAME) ? get_theme_stylebox("panel", TYPE_NAME) :
													 godot::Ref<godot::StyleBox>();
	for (const godot::Side side : { godot::SIDE_LEFT, godot::SIDE_TOP, godot::SIDE_RIGHT, godot::SIDE_BOTTOM }) {
		margins_[side] = frame_.is_valid() ? frame_->get_content_margin(side) : PADDING;
	}
	content_->set_offset(godot::SIDE_LEFT, margins_[godot::SIDE_LEFT]);
	content_->set_offset(godot::SIDE_TOP, margins_[godot::SIDE_TOP]);
	content_->set_offset(godot::SIDE_RIGHT, -margins_[godot::SIDE_RIGHT]);
	content_->set_offset(godot::SIDE_BOTTOM, -margins_[godot::SIDE_BOTTOM]);
	update_minimum_size();
}

void GubbinsFindingsView::reword() {
	reword_due_ = false;
	place_content();
	colours_ = host_->role_colours();
	++wording_;
	const GubbinsHost &host = *host_.ptr();
	empty_->set_text(host.translate("No findings: no rule has been raised."));
	detail_.hint->set_text(host.translate("Select a finding to see what it means and how to fix it."));
	for (godot::Label *muted : { empty_, detail_.hint, detail_.meta }) {
		muted->add_theme_color_override("font_color", colours_[ROLE_TEXT_MUTED]);
	}
	detail_.title->add_theme_color_override("font_color", colours_[ROLE_TEXT]);
	for (std::size_t section = 0; section < SECTION_HEADINGS.size(); ++section) {
		detail_.headings[section]->set_text(host.translate(SECTION_HEADINGS[section]));
		detail_.headings[section]->add_theme_color_override("font_color", colours_[ROLE_ACCENT]);
		detail_.texts[section]->add_theme_color_override("font_color", colours_[ROLE_TEXT]);
	}
	detail_.links_heading->set_text(host.translate("Documentation"));
	detail_.evidence_heading->set_text(host.translate("Evidence when raised"));
	for (godot::Label *heading : { detail_.links_heading, detail_.evidence_heading }) {
		heading->add_theme_color_override("font_color", colours_[ROLE_ACCENT]);
	}
	detail_.evidence->add_theme_color_override("font_color", colours_[ROLE_TEXT]);
	status_->add_theme_color_override("font_color", colours_[status_role_]);
	queue_redraw();
	if (active_) {
		refresh();
		detail_finding_.unref();
		show_detail();
	}
}

GubbinsFindingsView::State GubbinsFindingsView::state_of(const GubbinsFinding &finding) {
	if (finding.is_verified()) {
		return STATE_VERIFIED;
	}
	return finding.is_resolved() ? STATE_RESOLVED : STATE_STANDING;
}

bool GubbinsFindingsView::listed_before(const godot::Ref<GubbinsFinding> &first,
		const godot::Ref<GubbinsFinding> &second) {
	const State first_state = state_of(**first);
	const State second_state = state_of(**second);
	if (first_state != second_state) {
		return first_state < second_state;
	}
	const double first_cost = first->get_cost_ms();
	const double second_cost = second->get_cost_ms();
	if (std::isnan(first_cost) != std::isnan(second_cost)) {
		// A finding with no cost ranks last.
		return std::isnan(second_cost);
	}
	if (!std::isnan(first_cost) && first_cost != second_cost) {
		return first_cost > second_cost;
	}
	return first->get_rule_id() < second->get_rule_id();
}

void GubbinsFindingsView::take(const godot::Ref<GubbinsFinding> &finding) {
	if (finding.is_null()) {
		return;
	}
	const godot::String rule = finding->get_rule_id();
	for (godot::Ref<GubbinsFinding> &listed : listed_) {
		if (listed->get_rule_id() == rule) {
			// A rule raised again shows its newer finding; news of the older one changes nothing.
			if (finding->get_raised_usec() >= listed->get_raised_usec()) {
				listed = finding;
			}
			return;
		}
	}
	listed_.push_back(finding);
}

void GubbinsFindingsView::resync() {
	for (const godot::TypedArray<GubbinsFinding> &findings : { shown_->get_findings(), shown_->get_verifying() }) {
		for (int64_t index = 0; index < findings.size(); ++index) {
			take(findings[index]);
		}
	}
	refresh();
}

void GubbinsFindingsView::refresh() {
	++refreshes_;
	std::stable_sort(listed_.begin(), listed_.end(), &GubbinsFindingsView::listed_before);
	while (rows_.size() < listed_.size()) {
		add_row();
	}
	for (std::size_t index = 0; index < rows_.size(); ++index) {
		Row &row = rows_[index];
		if (index < listed_.size()) {
			write_row(row, listed_[index]);
			row.select->set_pressed_no_signal(listed_[index]->get_rule_id() == selected_rule_);
			row.box->show();
		} else {
			row.box->hide();
			row.shown.unref();
		}
	}
	empty_->set_visible(listed_.empty());
	if (get_selected_finding() != detail_finding_) {
		show_detail();
	} else if (detail_finding_.is_valid() && state_of(**detail_finding_) != detail_state_) {
		// Of what the detail shows, only the metadata line changes with the finding's state.
		write_detail_meta();
	}
}

void GubbinsFindingsView::write_row(Row &row, const godot::Ref<GubbinsFinding> &finding) {
	const State state = state_of(**finding);
	const double cost = finding->get_cost_ms();
	const int64_t cost_key = logic::quantise(cost, logic::ValueUnit::MILLISECONDS, COST_PRECISION);
	const bool same_finding = row.shown == finding && row.shown_wording == wording_;
	if (same_finding && row.shown_state == state && row.shown_cost == cost_key) {
		return;
	}
	const GubbinsHost &host = *host_.ptr();
	if (!same_finding) {
		const godot::Ref<GubbinsRule> rule = finding->get_rule();
		row.severity->set_text(host.translate(
				string_of(diagnose::severity_name(static_cast<diagnose::Severity>(finding->get_severity())))));
		const PaletteRole severity = severity_role(finding->get_severity());
		row.severity->set_theme_type_variation(GubbinsUiTheme::badge_type(severity));
		row.severity->add_theme_color_override("font_color", colours_[severity]);
		row.select->set_text(rule.is_valid() ? host.translate(rule->get_title()) : finding->get_rule_id());
		colour_button(*row.select, colours_[ROLE_TEXT], colours_[ROLE_ACCENT]);
		row.copy->set_text(host.translate("Copy prompt for an agent"));
		row.meta->add_theme_color_override("font_color", colours_[ROLE_TEXT_MUTED]);
		row.cost->add_theme_color_override("font_color", colours_[ROLE_TEXT]);
	}
	if (!same_finding || row.shown_cost != cost_key) {
		row.cost->set_text(value_text(cost, logic::ValueUnit::MILLISECONDS, COST_PRECISION));
	}
	if (!same_finding || row.shown_state != state) {
		static constexpr std::array<const char *, 3> STATE_NAMES{ "standing", "resolved", "verified" };
		static constexpr std::array<PaletteRole, 3> STATE_ROLES{ ROLE_ACCENT, ROLE_TEXT_MUTED, ROLE_GOOD };
		row.state->set_text(host.translate(STATE_NAMES[state]));
		row.state->set_theme_type_variation(GubbinsUiTheme::badge_type(STATE_ROLES[state]));
		row.state->add_theme_color_override("font_color", colours_[STATE_ROLES[state]]);
		// The moments it shows change with its state.
		row.meta->set_text(meta_text(**finding));
	}
	row.shown = finding;
	row.shown_state = state;
	row.shown_cost = cost_key;
	row.shown_wording = wording_;
}

godot::String GubbinsFindingsView::meta_text(const GubbinsFinding &finding) const {
	const GubbinsHost &host = *host_.ptr();
	godot::PackedStringArray parts;
	parts.push_back(finding.get_rule_id());
	const godot::Ref<GubbinsRule> rule = finding.get_rule();
	if (rule.is_valid() && !rule->get_area().is_empty()) {
		parts.push_back(host.translate(rule->get_area()));
	}
	parts.push_back(host.translate_filled("raised at {time}", { { "time", clock_text(finding.get_raised_usec()) } }));
	if (finding.is_resolved()) {
		parts.push_back(
				host.translate_filled("resolved at {time}", { { "time", clock_text(finding.get_resolved_usec()) } }));
	}
	if (finding.is_verified()) {
		parts.push_back(
				host.translate_filled("verified at {time}", { { "time", clock_text(finding.get_verified_usec()) } }));
	}
	const int64_t evidence = finding.get_evidence().size();
	if (evidence > 0) {
		parts.push_back(host.translate_filled(evidence == 1 ? "{count} evidence value" : "{count} evidence values",
				{ { "count", value_text(static_cast<double>(evidence), logic::ValueUnit::COUNT, 0) } }));
	}
	const godot::String verdict = finding.get_verdict();
	if (!verdict.is_empty()) {
		parts.push_back(host.translate("Bound by:") + " " + verdict);
	}
	return godot::String(META_SEPARATOR).join(parts);
}

void GubbinsFindingsView::write_detail_meta() {
	detail_state_ = state_of(**detail_finding_);
	detail_.meta->set_text(meta_text(**detail_finding_));
}

void GubbinsFindingsView::show_detail() {
	const godot::Ref<GubbinsFinding> finding = get_selected_finding();
	detail_finding_ = finding;
	shown_guidance_.unref();
	detail_.hint->set_visible(finding.is_null());
	detail_.body->set_visible(finding.is_valid());
	if (finding.is_null()) {
		return;
	}
	const GubbinsHost &host = *host_.ptr();
	const godot::Ref<GubbinsRule> rule = finding->get_rule();
	const godot::Ref<GubbinsGuidebook> book = guidebook();
	if (book.is_valid() && rule.is_valid() && !godot::String(rule->get_guidance_id()).is_empty()) {
		shown_guidance_ = book->get_guidance(rule->get_guidance_id());
	}
	const godot::Ref<GubbinsGuidance> &guidance = shown_guidance_;
	const bool known = guidance.is_valid();

	detail_.title->set_text(known ? host.translate(godot::StringName(guidance->get_title())) :
									(rule.is_valid() ? host.translate(rule->get_title()) : finding->get_rule_id()));
	write_detail_meta();
	const godot::Dictionary evidence = finding->get_evidence();
	const godot::Array metrics = evidence.keys();
	godot::PackedStringArray lines;
	for (int64_t index = 0; index < metrics.size(); ++index) {
		lines.push_back(godot::String(metrics[index]) + "  " + evidence_text(evidence[metrics[index]]));
	}
	lines.sort();
	detail_.evidence->set_text(godot::String("\n").join(lines));
	detail_.evidence_heading->set_visible(!lines.is_empty());
	detail_.evidence->set_visible(!lines.is_empty());

	detail_.texts[SECTION_MEANING]->set_text(known ? host.translate(godot::StringName(guidance->get_meaning())) :
													 host.translate("No guidance is installed for this rule."));
	detail_.texts[SECTION_CAUSES]->set_text(known ? guidance_list(host, guidance->get_causes(), false) : godot::String());
	detail_.texts[SECTION_CHECKS]->set_text(
			known ? guidance_list(host, guidance->get_first_checks(), true) : godot::String());
	detail_.texts[SECTION_FIXES]->set_text(known ? guidance_fixes(host, guidance->get_fixes()) : godot::String());
	detail_.texts[SECTION_VERIFY]->set_text(
			guidance_verify(host, known ? guidance->get_verify() : godot::String(), false));
	for (const Section section : { SECTION_CAUSES, SECTION_CHECKS, SECTION_FIXES }) {
		detail_.headings[section]->set_visible(known);
		detail_.texts[section]->set_visible(known);
	}

	const godot::TypedArray<GubbinsGuidanceLink> links =
			known ? guidance->get_links() : godot::TypedArray<GubbinsGuidanceLink>();
	std::size_t shown_links = 0;
	for (int64_t index = 0; index < links.size(); ++index) {
		const godot::Ref<GubbinsGuidanceLink> link = links[index];
		if (link.is_null()) {
			continue;
		}
		if (shown_links == detail_.link_pool.size()) {
			godot::LinkButton *button = memnew(godot::LinkButton);
			button->set_name(godot::String("Link") + godot::String::num_int64(static_cast<int64_t>(shown_links)));
			button->set_focus_mode(FOCUS_ALL);
			detail_.links->add_child(button);
			detail_.link_pool.push_back(button);
		}
		// A link button opens its address in the system's browser (`OS.shell_open`) when pressed.
		godot::LinkButton *button = detail_.link_pool[shown_links++];
		button->set_text(host.translate(godot::StringName(link->get_title())));
		button->set_uri(link->get_url());
		button->add_theme_color_override("font_color", colours_[ROLE_ACCENT]);
		button->show();
	}
	for (std::size_t index = shown_links; index < detail_.link_pool.size(); ++index) {
		detail_.link_pool[index]->hide();
	}
	detail_.links_heading->set_visible(shown_links > 0);
	detail_.links->set_visible(shown_links > 0);
}

godot::Ref<GubbinsGuidebook> GubbinsFindingsView::guidebook() const {
	return guidebook_.is_valid() ? guidebook_ : GubbinsGuidebook::get_shared();
}

void GubbinsFindingsView::set_diagnosis(const godot::Ref<GubbinsDiagnosis> &diagnosis) {
	if (diagnosis == diagnosis_) {
		return;
	}
	if (active_) {
		stop();
		diagnosis_ = diagnosis;
		start();
	} else {
		diagnosis_ = diagnosis;
	}
}

void GubbinsFindingsView::set_guidebook(const godot::Ref<GubbinsGuidebook> &guidebook) {
	guidebook_ = guidebook;
	if (builder_.is_valid()) {
		builder_->set_guidebook(guidebook_);
	}
	if (active_) {
		show_detail();
	}
}

void GubbinsFindingsView::set_show_background(bool show) {
	show_background_ = show;
	queue_redraw();
}

godot::TypedArray<GubbinsFinding> GubbinsFindingsView::get_shown_findings() const {
	godot::TypedArray<GubbinsFinding> shown;
	for (const godot::Ref<GubbinsFinding> &finding : listed_) {
		shown.push_back(finding);
	}
	return shown;
}

void GubbinsFindingsView::select_finding(const godot::Ref<GubbinsFinding> &finding) {
	selected_rule_ = finding.is_valid() ? finding->get_rule_id() : godot::String();
	if (!active_) {
		return;
	}
	for (std::size_t index = 0; index < listed_.size(); ++index) {
		rows_[index].select->set_pressed_no_signal(listed_[index]->get_rule_id() == selected_rule_);
	}
	show_detail();
}

godot::Ref<GubbinsFinding> GubbinsFindingsView::get_selected_finding() const {
	for (const godot::Ref<GubbinsFinding> &finding : listed_) {
		if (finding->get_rule_id() == selected_rule_) {
			return finding;
		}
	}
	return godot::Ref<GubbinsFinding>();
}

void GubbinsFindingsView::on_finding(const godot::Ref<GubbinsFinding> &finding) {
	take(finding);
	refresh();
}

void GubbinsFindingsView::on_costs_changed() {
	refresh();
}

void GubbinsFindingsView::on_host_changed() {
	apply_theme();
	reword();
}

void GubbinsFindingsView::on_select_pressed(int64_t row) {
	if (row >= 0 && static_cast<std::size_t>(row) < listed_.size()) {
		select_finding(listed_[static_cast<std::size_t>(row)]);
	}
}

void GubbinsFindingsView::on_copy_pressed(int64_t row) {
	if (row >= 0 && static_cast<std::size_t>(row) < listed_.size()) {
		copy_prompt(listed_[static_cast<std::size_t>(row)]);
	}
}

void GubbinsFindingsView::copy_prompt(const godot::Ref<GubbinsFinding> &finding) {
	if (!module_on_ || finding.is_null()) {
		return;
	}
	if (content_ == nullptr) {
		build();
	}
	if (host_.is_null()) {
		host_ = GubbinsHost::get_installed();
		colours_ = host_->role_colours();
	}
	const godot::Ref<GubbinsEvidence> evidence = GubbinsEvidence::gather(finding);
	const godot::Ref<GubbinsPrompt> prompt = builder_->build(evidence);
	if (prompt.is_null()) {
		set_status(host_->translate("The prompt could not be built: no prompt template was found."), ROLE_BAD);
		return;
	}
	previewed_ = finding;
	if (read_setting(PROMPT_PREVIEW_SETTING, true)) {
		set_status(godot::String(), ROLE_TEXT_MUTED);
		get_preview()->open(evidence, prompt);
		return;
	}
	const godot::String text = prompt->get_text();
	const bool to_clipboard = copy_to_clipboard(text);
	set_status(to_clipboard ? host_->translate("Copied the prompt for an agent without a preview "
											   "(gubbins/prompt/preview is off).") :
							  host_->translate("This display has no clipboard: the prompt was not copied."),
			to_clipboard ? ROLE_GOOD : ROLE_WARNING);
	emit_signal(SIGNAL_COPIED, finding, text, to_clipboard, false);
}

void GubbinsFindingsView::on_copied(const godot::String &text, bool to_clipboard) {
	set_status(to_clipboard ? host_->translate("Copied the prompt for an agent.") :
							  host_->translate("This display has no clipboard: the prompt was not copied."),
			to_clipboard ? ROLE_GOOD : ROLE_WARNING);
	emit_signal(SIGNAL_COPIED, previewed_, text, to_clipboard, true);
}

GubbinsPromptPreview *GubbinsFindingsView::get_preview() {
	if (!module_on_) {
		return nullptr;
	}
	if (preview_ == nullptr) {
		if (content_ == nullptr) {
			build();
		}
		preview_ = memnew(GubbinsPromptPreview);
		preview_->set_name("Preview");
		preview_->set_builder(builder_);
		preview_->connect("copied", callable_mp(this, &GubbinsFindingsView::on_copied));
		add_child(preview_, false, INTERNAL_MODE_BACK);
		share_theme();
	}
	return preview_;
}

void GubbinsFindingsView::set_status(const godot::String &text, PaletteRole role) {
	status_role_ = role;
	status_->set_text(text);
	status_->set_visible(!text.is_empty());
	status_->add_theme_color_override("font_color", colours_[role]);
}

godot::String GubbinsFindingsView::get_status() const {
	return status_ != nullptr ? status_->get_text() : godot::String();
}

void GubbinsFindingsView::on_hover(int64_t row, int64_t part) {
	if (row < 0 || static_cast<std::size_t>(row) >= rows_.size() || rows_[static_cast<std::size_t>(row)].shown.is_null()) {
		return;
	}
	const Row &hovered = rows_[static_cast<std::size_t>(row)];
	godot::Control *control = part == HOVER_SELECT ? static_cast<godot::Control *>(hovered.select) : hovered.copy;
	godot::String text;
	if (part == HOVER_SELECT) {
		const godot::Ref<GubbinsRule> rule = hovered.shown->get_rule();
		text = hovered.shown->get_rule_id() +
				(rule.is_valid() ? "\n" + host_->translate("Raised when:") + " " + rule->get_trigger() : godot::String());
	} else {
		text = host_->translate("Build a prompt for a coding agent from this finding's evidence, to see before it is "
								"copied.");
	}
	// Where the host shows none, Godot's own tooltip shows the same text.
	control->set_tooltip_text(tooltip_.show(host_, text, control->get_global_rect()) ? godot::String() : text);
}

void GubbinsFindingsView::on_unhover() {
	tooltip_.hide();
}

void GubbinsFindingsView::on_content_resized() {
	update_minimum_size();
}

godot::Vector2 GubbinsFindingsView::_get_minimum_size() const {
	return content_ != nullptr ? content_->get_combined_minimum_size() +
					godot::Vector2(margins_[godot::SIDE_LEFT] + margins_[godot::SIDE_RIGHT],
							margins_[godot::SIDE_TOP] + margins_[godot::SIDE_BOTTOM]) :
								 godot::Vector2();
}

} // namespace gubbins
