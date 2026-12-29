#include "modules/guide/gubbins_findings_view.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>

#include <godot_cpp/classes/h_flow_container.hpp>
#include <godot_cpp/classes/margin_container.hpp>
#include <godot_cpp/classes/panel.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/theme.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/rect2.hpp>

#include "core/changed_signal.h"
#include "core/figures/figure_text.h"
#include "core/gubbins_modules.h"
#include "core/gubbins_ui_theme.h"
#include "core/logic/value_format.h"
#include "core/project_setting.h"
#include "core/text.h"
#include "modules/diagnose/logic/rule_engine.h"
#include "modules/guide/clause_text.h"
#include "modules/guide/clipboard.h"
#include "modules/guide/gubbins_evidence.h"
#include "modules/guide/gubbins_prompt_preview.h"
#include "modules/guide/guidance_text.h"
#include "modules/guide/guide_settings.h"

namespace gubbins {

namespace {

const char *const SIGNAL_COPIED = "prompt_copied";
const char *const SIGNAL_REWRITE_COPIED = "rewrite_prompt_copied";
const char *const SIGNALS_OF_A_FINDING[] = { "finding_raised", "finding_resolved", "finding_verified" };
const char *const SIGNAL_COSTS = "costs_changed";
const char *const SIGNAL_ADVICE = "advice_changed";

/// What joins the parts of a metadata line: the line breaks only here, never inside a part.
const char32_t *const META_SEPARATOR = U"  \u00b7  ";
/// What joins the words of one part of a metadata line, so "raised at 0:05.1" stays whole.
const char32_t *const NO_BREAK_SPACE = U"\u00a0";
/// What marks an item of a list that is not numbered.
const char32_t *const BULLET = U"\u2022";

/// The view's spacing, in pixels, where its theme gives no frame.
constexpr float PADDING = 8.0f;
/// The theme type whose `panel` style box draws the view's background and sets the space inside its edge.
constexpr const char *TYPE_NAME = "GubbinsFindingsView";
/// The theme type variations of the split between the list and the guidance, and of a muted message.
constexpr const char *TYPE_SPLIT = "GubbinsFindingsSplit";
constexpr const char *TYPE_HINT = "GubbinsHint";
/// The least height of the guidance, so it never closes up in a short view.
constexpr float PANE_MIN_HEIGHT = 96.0f;
/// The share of the view's height the list may take before it scrolls; the guidance has the rest.
constexpr float LIST_MAX_SHARE = 0.5f;
/// The column a list item's mark hangs in, so each item's text lines up with the one above it.
constexpr float HANGING_INDENT = 16.0f;
/// The selected row's accent bar: its width, and how far in from the row's top and bottom it ends.
constexpr float BAR_WIDTH = 2.0f;
constexpr float BAR_INSET = 8.0f;
/// Selections closer together than this (a key held down) change at once.
constexpr uint64_t REPEAT_MSEC = 150;
/// The precision a cost is shown with.
constexpr int COST_PRECISION = 2;

/// Each section of the guidance shown: its heading, in `Detail::headings` order.
enum Section : std::uint8_t { SECTION_MEANING, SECTION_CAUSES, SECTION_CHECKS, SECTION_FIXES, SECTION_VERIFY };
constexpr std::array<const char *, 5> SECTION_HEADINGS{ "What it means", "Likely causes", "Check first",
	"Fixes and their trade-offs", "Verify the fix" };

/// Each list of the rewrite advice: its heading, in `AdviceDetail::headings` order.
enum AdviceList : std::uint8_t { ADVICE_STEPS, ADVICE_WHY_NOT, ADVICE_SOURCES };
constexpr std::array<const char *, 3> ADVICE_HEADINGS{ "Do this first", "Why not the other rewrites",
	"What the advice rests on" };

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
	return pane;
}

godot::VBoxContainer *new_column(const godot::String &name) {
	godot::VBoxContainer *column = memnew(godot::VBoxContainer);
	column->set_name(name);
	column->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
	return column;
}

/// A line of a row: its parts side by side, letting the pointer through to the row's button below.
godot::HBoxContainer *new_line(const godot::String &name) {
	godot::HBoxContainer *line = memnew(godot::HBoxContainer);
	line->set_name(name);
	line->set_mouse_filter(godot::Control::MOUSE_FILTER_IGNORE);
	return line;
}

/// A badge: a short word on a tinted fill, centred on its line.
godot::Label *new_badge(const godot::String &name, godot::BitField<godot::Control::SizeFlags> vertical) {
	godot::Label *badge = new_label(name);
	badge->set_v_size_flags(vertical);
	badge->set_vertical_alignment(godot::VERTICAL_ALIGNMENT_CENTER);
	return badge;
}

/// `part` of a metadata line, its spaces made non-breaking so the line never breaks inside it.
godot::String whole(const godot::String &part) {
	return part.replace(" ", NO_BREAK_SPACE);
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

/// `value` of the evidence `expression` as the detail shows it: a number with its unit, anything else as text.
godot::String evidence_text(const godot::String &expression, const godot::Variant &value, const GubbinsHost &host) {
	const bool is_number = value.get_type() == godot::Variant::INT || value.get_type() == godot::Variant::FLOAT;
	return is_number ? figure_value(expression, static_cast<double>(value), host) : value.stringify();
}

/// The key of a cost: two costs show the same text only if they have the same key.
int64_t key_of_cost(double cost) {
	// Not nothing, but less than the precision shows ("< 0.01 ms"). No other cost has it.
	constexpr int64_t BELOW_PRECISION = logic::UNAVAILABLE + 1;
	const int64_t key = logic::quantise(cost, logic::ValueUnit::MILLISECONDS, COST_PRECISION);
	return key == 0 && cost > 0.0 ? BELOW_PRECISION : key;
}

/// Adds the line "`heading` `text`" to `lines` where there is a text.
void add_line(godot::String &lines, const godot::String &heading, const godot::String &text) {
	if (!text.is_empty()) {
		lines += (lines.is_empty() ? godot::String() : godot::String("\n")) + heading + " " + text;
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
	ClassDB::bind_method(D_METHOD("copy_rewrite_prompt", "finding"), &GubbinsFindingsView::copy_rewrite_prompt);
	ClassDB::bind_method(D_METHOD("get_preview"), &GubbinsFindingsView::get_preview);
	ClassDB::bind_method(D_METHOD("get_status"), &GubbinsFindingsView::get_status);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "diagnosis", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsDiagnosis",
						 godot::PROPERTY_USAGE_NONE),
			"set_diagnosis", "get_diagnosis");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "guidebook", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsGuidebook",
						 godot::PROPERTY_USAGE_NONE),
			"set_guidebook", "get_guidebook");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_background"), "set_show_background", "get_show_background");

	for (const char *signal : { SIGNAL_COPIED, SIGNAL_REWRITE_COPIED }) {
		ADD_SIGNAL(godot::MethodInfo(signal,
				PropertyInfo(Variant::OBJECT, "finding", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsFinding"),
				PropertyInfo(Variant::STRING, "text"), PropertyInfo(Variant::BOOL, "to_clipboard"),
				PropertyInfo(Variant::BOOL, "previewed")));
	}
}

GubbinsFindingsView::GubbinsFindingsView() {
	module_on_ = GubbinsModules::is_active(GUIDE_MODULE);
	set_clip_contents(true);
}

GubbinsFindingsView::~GubbinsFindingsView() {
	if (rewrites_.is_valid()) {
		rewrites_->unwatch(shown_);
	}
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
	// What advises now watches the findings from here on, and the rows read its advice afresh.
	rewrites_ = GubbinsRewriteSource::get_installed();
	if (rewrites_.is_valid() && !rewrites_->serves()) {
		rewrites_.unref();
	}
	++advice_;
	if (rewrites_.is_valid()) {
		rewrites_->connect(SIGNAL_ADVICE, callable_mp(this, &GubbinsFindingsView::on_advice_changed));
		rewrites_->watch(shown_);
	}
	resync();
}

void GubbinsFindingsView::stop() {
	if (rewrites_.is_valid()) {
		rewrites_->disconnect(SIGNAL_ADVICE, callable_mp(this, &GubbinsFindingsView::on_advice_changed));
		rewrites_->unwatch(shown_);
		rewrites_.unref();
	}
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
	finish_motion_all();
}

void GubbinsFindingsView::finish_motion_all() {
	for (Row &row : rows_) {
		// The pointer is not over a hidden view's rows: their hovers go, at once.
		row.hover.set_shown(false, motion::Kind::HOVER_IN, motion::Kind::HOVER_OUT, false);
		row.copy_hover.set_shown(false, motion::Kind::HOVER_IN, motion::Kind::HOVER_OUT, false);
		row.rewrite_hover.set_shown(false, motion::Kind::HOVER_IN, motion::Kind::HOVER_OUT, false);
		row.selected.finish();
		motion::finish(row.severity_motion);
		motion::finish(row.state_motion);
		motion::finish(row.reveal_fade);
		motion::finish(row.reveal_height);
	}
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

	// The list takes its rows' height (`fit_list`), the guidance the rest; the split between them can be dragged.
	split_ = memnew(godot::VSplitContainer);
	split_->set_name("Split");
	split_->set_theme_type_variation(TYPE_SPLIT);
	split_->set_v_size_flags(SIZE_EXPAND_FILL);
	split_->connect("resized", callable_mp(this, &GubbinsFindingsView::fit_list));
	content_->add_child(split_);

	list_pane_ = new_pane("List");
	split_->add_child(list_pane_);
	list_ = new_column("Rows");
	list_->set_theme_type_variation(GubbinsUiTheme::TYPE_LIST);
	list_->connect("minimum_size_changed", callable_mp(this, &GubbinsFindingsView::fit_list));
	list_pane_->add_child(list_);
	empty_ = new_text("Empty");
	empty_->set_theme_type_variation(TYPE_HINT);
	list_->add_child(empty_);

	godot::ScrollContainer *detail_pane = new_pane("Guidance");
	detail_pane->set_v_size_flags(SIZE_EXPAND_FILL);
	detail_pane->set_custom_minimum_size(godot::Vector2(0.0f, PANE_MIN_HEIGHT));
	split_->add_child(detail_pane);
	godot::VBoxContainer *detail = new_column("Detail");
	detail_pane->add_child(detail);
	detail_.hint = new_text("Hint");
	detail_.hint->set_theme_type_variation(TYPE_HINT);
	detail->add_child(detail_.hint);
	detail_.body = new_column("Body");
	detail_.body->hide();
	detail->add_child(detail_.body);
	detail_.head = new_column("Head");
	detail_.head->set_theme_type_variation(GubbinsUiTheme::TYPE_LIST);
	detail_.body->add_child(detail_.head);
	detail_.title = new_text("Title");
	detail_.title->set_theme_type_variation("HeaderMedium");
	detail_.head->add_child(detail_.title);
	detail_.meta = new_text("Meta");
	detail_.meta->set_theme_type_variation(GubbinsUiTheme::TYPE_META);
	detail_.head->add_child(detail_.meta);
	build_advice(*detail_.body);
	static_assert(SECTION_HEADINGS.size() == SECTIONS);
	for (std::size_t section = 0; section < SECTION_HEADINGS.size(); ++section) {
		if (section == SECTION_VERIFY) {
			// The documentation comes before how the fix is verified, as in the prompt.
			detail_.links_heading = new_label("LinksHeading");
			detail_.links_heading->set_theme_type_variation(GubbinsUiTheme::TYPE_SECTION);
			detail_.body->add_child(detail_.links_heading);
			detail_.links = new_column("Links");
			detail_.links->set_theme_type_variation(GubbinsUiTheme::TYPE_LIST);
			detail_.body->add_child(detail_.links);
		}
		if (section == SECTION_FIXES) {
			// What the rule saw comes before what to do about it.
			detail_.evidence_heading = new_label("EvidenceHeading");
			detail_.evidence_heading->set_theme_type_variation(GubbinsUiTheme::TYPE_SECTION);
			detail_.body->add_child(detail_.evidence_heading);
			detail_.evidence = new_text("Evidence");
			detail_.evidence->set_theme_type_variation(GubbinsUiTheme::TYPE_NUMBER);
			detail_.body->add_child(detail_.evidence);
		}
		const godot::String number = godot::String::num_int64(static_cast<int64_t>(section));
		godot::Label *heading = new_label("Heading" + number);
		heading->set_theme_type_variation(GubbinsUiTheme::TYPE_SECTION);
		detail_.body->add_child(heading);
		detail_.headings[section] = heading;
		if (section == SECTION_MEANING || section == SECTION_VERIFY) {
			detail_.texts[section] = new_text("Text" + number);
			detail_.texts[section]->set_theme_type_variation(GubbinsUiTheme::TYPE_COPY);
			detail_.body->add_child(detail_.texts[section]);
		} else {
			detail_.lists[section].box = new_column("Text" + number);
			detail_.lists[section].box->set_theme_type_variation(GubbinsUiTheme::TYPE_LIST);
			detail_.body->add_child(detail_.lists[section].box);
		}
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

void GubbinsFindingsView::build_advice(godot::VBoxContainer &parent) {
	AdviceDetail &advice = detail_.advice;
	advice.box = new_column("Rewrite");
	advice.box->hide();
	parent.add_child(advice.box);
	advice.heading = new_label("Heading");
	advice.heading->set_theme_type_variation(GubbinsUiTheme::TYPE_TITLE);
	advice.box->add_child(advice.heading);
	advice.summary = new_text("Summary");
	advice.summary->set_theme_type_variation(GubbinsUiTheme::TYPE_COPY);
	advice.box->add_child(advice.summary);
	static_assert(ADVICE_HEADINGS.size() == ADVICE_LISTS);
	for (std::size_t list = 0; list < ADVICE_HEADINGS.size(); ++list) {
		const godot::String number = godot::String::num_int64(static_cast<int64_t>(list));
		advice.headings[list] = new_label("Heading" + number);
		advice.headings[list]->set_theme_type_variation(GubbinsUiTheme::TYPE_SECTION);
		advice.box->add_child(advice.headings[list]);
		advice.lists[list].box = new_column("Text" + number);
		advice.lists[list].box->set_theme_type_variation(GubbinsUiTheme::TYPE_LIST);
		advice.box->add_child(advice.lists[list].box);
	}
}

GubbinsFindingsView::Row &GubbinsFindingsView::add_row() {
	const int64_t index = static_cast<int64_t>(rows_.size());
	Row &row = rows_.emplace_back();
	// The slot holds the row at its top, at the row's full width and height; the slot's own height is the share of it
	// the list shows (all of it, but while a new finding's row eases open).
	row.slot = memnew(godot::Control);
	row.slot->set_name(godot::String("Row") + godot::String::num_int64(index));
	row.slot->set_mouse_filter(MOUSE_FILTER_IGNORE);
	list_->add_child(row.slot);
	row.box = memnew(godot::PanelContainer);
	row.box->set_name("Box");
	row.box->set_theme_type_variation(GubbinsUiTheme::TYPE_ROW);
	row.box->set_anchors_and_offsets_preset(PRESET_TOP_WIDE);
	// The row is hovered while the pointer is over any part of it (its buttons let the pointer through).
	row.box->set_mouse_filter(MOUSE_FILTER_PASS);
	row.box->connect("mouse_entered", callable_mp(this, &GubbinsFindingsView::on_row_entered).bind(index));
	row.box->connect("mouse_exited", callable_mp(this, &GubbinsFindingsView::on_row_exited).bind(index));
	row.box->connect("minimum_size_changed", callable_mp(this, &GubbinsFindingsView::on_row_resized).bind(index));
	row.slot->add_child(row.box);

	row.hover.build(*row.box, GubbinsUiTheme::TYPE_ROW_HOVER, "Hover", false);
	godot::Panel *selected = row.selected.build(*row.box, GubbinsUiTheme::TYPE_ROW_SELECTED, "Selected", false);
	godot::Panel *bar = memnew(godot::Panel);
	bar->set_name("Bar");
	bar->set_theme_type_variation(GubbinsUiTheme::TYPE_ROW_BAR);
	bar->set_mouse_filter(MOUSE_FILTER_IGNORE);
	bar->set_anchor(godot::SIDE_BOTTOM, 1.0f);
	bar->set_offset(godot::SIDE_TOP, BAR_INSET);
	bar->set_offset(godot::SIDE_RIGHT, BAR_WIDTH);
	bar->set_offset(godot::SIDE_BOTTOM, -BAR_INSET);
	selected->add_child(bar);

	row.select = memnew(godot::Button);
	row.select->set_name("Select");
	row.select->set_toggle_mode(true);
	row.select->set_button_group(select_group_);
	row.select->set_flat(true);
	row.select->set_mouse_filter(MOUSE_FILTER_PASS);
	row.select->connect("pressed", callable_mp(this, &GubbinsFindingsView::on_select_pressed).bind(index));
	row.select->connect("mouse_entered",
			callable_mp(this, &GubbinsFindingsView::on_hover).bind(index, static_cast<int64_t>(HOVER_SELECT)));
	row.select->connect("mouse_exited", callable_mp(this, &GubbinsFindingsView::on_unhover));
	row.box->add_child(row.select);

	godot::MarginContainer *pad = memnew(godot::MarginContainer);
	pad->set_name("Pad");
	pad->set_theme_type_variation(GubbinsUiTheme::TYPE_ROW_CONTENT);
	pad->set_mouse_filter(MOUSE_FILTER_IGNORE);
	row.box->add_child(pad);
	godot::VBoxContainer *body = new_column("Body");
	body->set_theme_type_variation(GubbinsUiTheme::TYPE_LIST);
	body->set_mouse_filter(MOUSE_FILTER_IGNORE);
	pad->add_child(body);

	// Line 1: the severity, the whole title and the cost at the right edge.
	godot::HBoxContainer *line = new_line("Line");
	body->add_child(line);
	row.severity = new_badge("Severity", SIZE_SHRINK_BEGIN);
	line->add_child(row.severity);
	row.title = new_text("Title");
	row.title->set_theme_type_variation(GubbinsUiTheme::TYPE_TITLE);
	line->add_child(row.title);
	godot::HBoxContainer *figure = new_line("Figure");
	figure->set_theme_type_variation(GubbinsUiTheme::TYPE_FIGURE);
	figure->set_v_size_flags(SIZE_SHRINK_BEGIN);
	line->add_child(figure);
	row.cost = new_label("Cost");
	row.cost->set_theme_type_variation(GubbinsUiTheme::TYPE_NUMBER);
	figure->add_child(row.cost);
	row.unit = new_label("Unit");
	row.unit->set_theme_type_variation(GubbinsUiTheme::TYPE_UNIT);
	figure->add_child(row.unit);

	// Line 2: the state, and what helps to choose a finding, whole, on as many lines as it takes.
	godot::HBoxContainer *footer = new_line("Footer");
	body->add_child(footer);
	row.state = new_badge("State", SIZE_SHRINK_BEGIN);
	footer->add_child(row.state);
	row.meta = new_text("Meta");
	row.meta->set_theme_type_variation(GubbinsUiTheme::TYPE_META);
	row.meta->set_v_size_flags(SIZE_SHRINK_CENTER);
	footer->add_child(row.meta);
	// Line 3: the actions at the right edge, the second only while rewrite advice is ready. In a view too narrow for
	// both, the second goes to a line of its own, so it never widens the row.
	godot::HFlowContainer *actions = memnew(godot::HFlowContainer);
	actions->set_name("Actions");
	actions->set_alignment(godot::FlowContainer::ALIGNMENT_END);
	actions->set_mouse_filter(MOUSE_FILTER_IGNORE);
	body->add_child(actions);
	row.copy = add_action(*actions, row.copy_hover, "Copy", HOVER_COPY,
			callable_mp(this, &GubbinsFindingsView::on_copy_pressed), index);
	row.rewrite = add_action(*actions, row.rewrite_hover, "Rewrite", HOVER_REWRITE,
			callable_mp(this, &GubbinsFindingsView::on_rewrite_pressed), index);
	row.rewrite->hide();
	fit_slot(row);
	return row;
}

godot::Button *GubbinsFindingsView::add_action(godot::Control &parent, EasedLayer &hover, const godot::String &name,
		HoverPart part, const godot::Callable &pressed, int64_t index) {
	const auto which = static_cast<int64_t>(part);
	godot::Button *button = memnew(godot::Button);
	button->set_name(name);
	button->set_theme_type_variation(GubbinsUiTheme::TYPE_GHOST_BUTTON);
	button->set_mouse_filter(MOUSE_FILTER_PASS);
	button->set_v_size_flags(SIZE_SHRINK_CENTER);
	button->connect("pressed", pressed.bind(index));
	button->connect("mouse_entered", callable_mp(this, &GubbinsFindingsView::on_hover).bind(index, which));
	button->connect("mouse_entered",
			callable_mp(this, &GubbinsFindingsView::on_action_hovered).bind(index, which, true));
	button->connect("mouse_exited", callable_mp(this, &GubbinsFindingsView::on_unhover));
	button->connect("mouse_exited",
			callable_mp(this, &GubbinsFindingsView::on_action_hovered).bind(index, which, false));
	hover.build(*button, GubbinsUiTheme::TYPE_GHOST_HIGHLIGHT, "Hover", true);
	parent.add_child(button);
	return button;
}

void GubbinsFindingsView::write_list(BulletList &list, const godot::PackedStringArray &items, bool numbered) {
	// An empty list says so, without a mark.
	const int64_t count = items.is_empty() ? 1 : items.size();
	while (static_cast<int64_t>(list.items.size()) < count) {
		const godot::String number = godot::String::num_int64(static_cast<int64_t>(list.items.size()));
		godot::HBoxContainer *line = memnew(godot::HBoxContainer);
		line->set_name("Item" + number);
		// The mark's column is the indent: the text starts at its edge.
		line->add_theme_constant_override("separation", 0);
		godot::Label *mark = new_label("Mark");
		mark->set_theme_type_variation(TYPE_HINT);
		mark->set_custom_minimum_size(godot::Vector2(HANGING_INDENT, 0.0f));
		mark->set_v_size_flags(SIZE_SHRINK_BEGIN);
		line->add_child(mark);
		godot::Label *text = new_text("Text");
		text->set_theme_type_variation(GubbinsUiTheme::TYPE_COPY);
		line->add_child(text);
		colour_text(*mark, TYPE_HINT, ROLE_TEXT_MUTED);
		colour_text(*text, GubbinsUiTheme::TYPE_COPY, ROLE_TEXT);
		list.box->add_child(line);
		list.lines.push_back(line);
		list.items.push_back({ mark, text });
	}
	for (std::size_t index = 0; index < list.items.size(); ++index) {
		const bool shown = static_cast<int64_t>(index) < count;
		list.lines[index]->set_visible(shown);
		if (!shown) {
			continue;
		}
		const auto &[mark, text] = list.items[index];
		if (items.is_empty()) {
			mark->set_text(godot::String());
			text->set_text(host_->translate(GUIDANCE_NONE));
			continue;
		}
		mark->set_text(numbered ? godot::String::num_int64(static_cast<int64_t>(index) + 1) + "." : godot::String(BULLET));
		text->set_text(items[static_cast<int64_t>(index)]);
	}
}

void GubbinsFindingsView::colour_list(const BulletList &list) {
	for (const auto &[mark, text] : list.items) {
		colour_text(*mark, TYPE_HINT, ROLE_TEXT_MUTED);
		colour_text(*text, GubbinsUiTheme::TYPE_COPY, ROLE_TEXT);
	}
}

void GubbinsFindingsView::fit_slot(Row &row) {
	const float height = row.box->get_combined_minimum_size().y;
	row.slot->set_custom_minimum_size(godot::Vector2(0.0f, height * static_cast<float>(row.reveal)));
	// Clipped only while it opens, so the focus ring drawn outside a row at rest is never cut.
	row.slot->set_clip_contents(row.reveal < 1.0);
}

void GubbinsFindingsView::fit_list() {
	if (list_pane_ == nullptr) {
		return;
	}
	const float rows = list_->get_combined_minimum_size().y;
	const float available = split_->get_size().y;
	const float cap = available > 0.0f ? std::max(PANE_MIN_HEIGHT, available * LIST_MAX_SHARE) : rows;
	list_pane_->set_custom_minimum_size(godot::Vector2(0.0f, std::min(rows, cap)));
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
	for (godot::Label *muted : { empty_, detail_.hint }) {
		colour_text(*muted, TYPE_HINT, ROLE_TEXT_MUTED);
	}
	colour_text(*detail_.meta, GubbinsUiTheme::TYPE_META, ROLE_TEXT_MUTED);
	colour_text(*detail_.title, "HeaderMedium", ROLE_TEXT);
	for (std::size_t section = 0; section < SECTION_HEADINGS.size(); ++section) {
		detail_.headings[section]->set_text(host.translate(SECTION_HEADINGS[section]));
		colour_text(*detail_.headings[section], GubbinsUiTheme::TYPE_SECTION, ROLE_TEXT_MUTED);
		if (detail_.texts[section] != nullptr) {
			colour_text(*detail_.texts[section], GubbinsUiTheme::TYPE_COPY, ROLE_TEXT);
		}
		colour_list(detail_.lists[section]);
	}
	AdviceDetail &advice = detail_.advice;
	advice.heading->set_text(host.translate("Rewrite advice"));
	colour_text(*advice.heading, GubbinsUiTheme::TYPE_TITLE, ROLE_TEXT);
	colour_text(*advice.summary, GubbinsUiTheme::TYPE_COPY, ROLE_TEXT);
	for (std::size_t list = 0; list < ADVICE_HEADINGS.size(); ++list) {
		advice.headings[list]->set_text(host.translate(ADVICE_HEADINGS[list]));
		colour_text(*advice.headings[list], GubbinsUiTheme::TYPE_SECTION, ROLE_TEXT_MUTED);
		colour_list(advice.lists[list]);
	}
	detail_.links_heading->set_text(host.translate("Documentation"));
	detail_.evidence_heading->set_text(host.translate("Evidence when raised"));
	for (godot::Label *heading : { detail_.links_heading, detail_.evidence_heading }) {
		colour_text(*heading, GubbinsUiTheme::TYPE_SECTION, ROLE_TEXT_MUTED);
	}
	colour_text(*detail_.evidence, GubbinsUiTheme::TYPE_NUMBER, ROLE_TEXT);
	// A status is a state, so it always takes its role's colour.
	status_->add_theme_color_override("font_color", colours_[status_role_]);
	queue_redraw();
	if (active_) {
		refresh();
		detail_finding_.unref();
		show_detail();
	}
}

bool GubbinsFindingsView::themed(const godot::StringName &type) const {
	const godot::Ref<godot::Theme> worn = get_theme();
	return worn.is_valid() && worn->has_color("font_color", type);
}

void GubbinsFindingsView::colour_text(godot::Control &control, const godot::StringName &type, PaletteRole role) {
	// The shipped theme tunes each text's colour for its palette; a theme without the type takes the role's.
	if (themed(type)) {
		control.remove_theme_color_override("font_color");
	} else {
		control.add_theme_color_override("font_color", colours_[role]);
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

bool GubbinsFindingsView::take(const godot::Ref<GubbinsFinding> &finding) {
	if (finding.is_null()) {
		return false;
	}
	const godot::String rule = finding->get_rule_id();
	for (godot::Ref<GubbinsFinding> &listed : listed_) {
		if (listed->get_rule_id() == rule) {
			// A rule raised again shows its newer finding; news of the older one changes nothing.
			if (finding->get_raised_usec() >= listed->get_raised_usec()) {
				listed = finding;
			}
			return false;
		}
	}
	listed_.push_back(finding);
	return true;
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
			row.slot->show();
		} else {
			row.slot->hide();
			row.hover.set_shown(false, motion::Kind::HOVER_IN, motion::Kind::HOVER_OUT, false);
			row.shown.unref();
		}
	}
	// A reorder moves the selection to another row: it goes there at once, as the rows' text does.
	show_selection(false);
	for (const godot::String &rule : new_rules_) {
		for (std::size_t index = 0; index < listed_.size(); ++index) {
			if (listed_[index]->get_rule_id() == rule) {
				reveal_row(index);
			}
		}
	}
	new_rules_.clear();
	empty_->set_visible(listed_.empty());
	if (get_selected_finding() != detail_finding_) {
		show_detail();
	}
	if (detail_finding_.is_valid() && state_of(**detail_finding_) != detail_state_) {
		// Of what the detail shows, only the metadata line changes with the finding's state.
		write_detail_meta();
	}
	if (detail_advice_ != advice_) {
		show_advice();
	}
}

void GubbinsFindingsView::show_selection(bool ease) {
	for (std::size_t index = 0; index < listed_.size() && index < rows_.size(); ++index) {
		Row &row = rows_[index];
		const bool chosen = listed_[index]->get_rule_id() == selected_rule_;
		row.select->set_pressed_no_signal(chosen);
		row.selected.set_shown(chosen, motion::Kind::COLOUR, motion::Kind::COLOUR, ease);
	}
	for (std::size_t index = listed_.size(); index < rows_.size(); ++index) {
		rows_[index].selected.set_shown(false, motion::Kind::COLOUR, motion::Kind::COLOUR, false);
	}
}

void GubbinsFindingsView::reveal_row(std::size_t index) {
	Row &row = rows_[index];
	// The fade is short even with reduced motion; the height opens at once there.
	const godot::Ref<godot::Tween> fade =
			motion::start(*row.slot, row.reveal_fade, motion::Kind::NEW_ROW, motion::Channel::FADE);
	if (fade.is_valid()) {
		row.slot->set_modulate(godot::Color(1.0f, 1.0f, 1.0f, 0.0f));
		fade->tween_property(row.slot, godot::NodePath("modulate:a"), 1.0,
				motion::seconds(motion::Kind::NEW_ROW, motion::Channel::FADE));
	} else {
		row.slot->set_modulate(godot::Color(1.0f, 1.0f, 1.0f, 1.0f));
	}
	const godot::Ref<godot::Tween> height =
			motion::start(*row.slot, row.reveal_height, motion::Kind::NEW_ROW, motion::Channel::MOVE);
	if (height.is_valid()) {
		height->tween_method(callable_mp(this, &GubbinsFindingsView::set_reveal).bind(static_cast<int64_t>(index)),
				0.0, 1.0, motion::seconds(motion::Kind::NEW_ROW, motion::Channel::MOVE));
		set_reveal(0.0, static_cast<int64_t>(index));
	} else {
		set_reveal(1.0, static_cast<int64_t>(index));
	}
}

void GubbinsFindingsView::set_reveal(double share, int64_t index) {
	if (index >= 0 && static_cast<std::size_t>(index) < rows_.size()) {
		Row &row = rows_[static_cast<std::size_t>(index)];
		row.reveal = share;
		fit_slot(row);
	}
}

void GubbinsFindingsView::write_row(Row &row, const godot::Ref<GubbinsFinding> &finding) {
	const State state = state_of(**finding);
	const double cost = finding->get_cost_ms();
	const int64_t cost_key = key_of_cost(cost);
	const bool same_finding = row.shown == finding && row.shown_wording == wording_;
	const bool same_advice = same_finding && row.shown_advice == advice_;
	if (same_advice && row.shown_state == state && row.shown_cost == cost_key) {
		return;
	}
	const GubbinsHost &host = *host_.ptr();
	if (!same_finding) {
		const godot::Ref<GubbinsRule> rule = finding->get_rule();
		row.severity->set_text(host.translate(
				string_of(diagnose::severity_name(static_cast<diagnose::Severity>(finding->get_severity())))));
		const PaletteRole severity = severity_role(finding->get_severity());
		const godot::StringName severity_type = GubbinsUiTheme::badge_type(severity);
		restyle_badge(*row.severity, severity_type, colours_[severity], themed(severity_type), row.severity_motion,
				false);
		const godot::String title = rule.is_valid() ? host.translate(rule->get_title()) : finding->get_rule_id();
		row.title->set_text(title);
		row.select->set_accessibility_name(title);
		colour_text(*row.title, GubbinsUiTheme::TYPE_TITLE, ROLE_TEXT);
		colour_text(*row.cost, GubbinsUiTheme::TYPE_NUMBER, ROLE_TEXT);
		colour_text(*row.unit, GubbinsUiTheme::TYPE_UNIT, ROLE_TEXT_MUTED);
		colour_text(*row.meta, GubbinsUiTheme::TYPE_META, ROLE_TEXT_MUTED);
		row.copy->set_text(host.translate("Copy prompt for an agent"));
		const godot::Ref<godot::Texture2D> icon = has_theme_icon("copy", GubbinsUiTheme::TYPE_ICONS) ?
				get_theme_icon("copy", GubbinsUiTheme::TYPE_ICONS) :
				godot::Ref<godot::Texture2D>();
		row.copy->set_button_icon(icon);
		row.rewrite->set_button_icon(icon);
		row.rewrite->set_text(host.translate("Copy rewrite prompt"));
	}
	if (!same_finding || row.shown_cost != cost_key) {
		// The figure and its unit apart, as the one formatter writes them ("5.00 ms"); a word has no unit.
		const godot::Ref<GubbinsRule> rule = finding->get_rule();
		const bool no_time = rule.is_valid() && rule->costs_no_frame_time();
		const bool is_word = no_time || std::isnan(cost);
		const godot::String text = no_time ? host.translate("none") :
				is_word						? host.translate("not measured") :
											  measured_text(cost, logic::ValueUnit::MILLISECONDS, COST_PRECISION);
		const int64_t space = is_word ? -1 : text.rfind(" ");
		row.cost->set_text(space < 0 ? text : text.substr(0, space));
		row.unit->set_text(space < 0 ? godot::String() : text.substr(space + 1));
		row.unit->set_visible(space >= 0);
	}
	if (!same_finding || row.shown_state != state) {
		static constexpr std::array<const char *, 3> STATE_NAMES{ "standing", "resolved", "verified" };
		// A state is quiet until it is good news: only a verified fix takes a colour.
		static constexpr std::array<PaletteRole, 3> STATE_ROLES{ ROLE_TEXT_MUTED, ROLE_TEXT_MUTED, ROLE_GOOD };
		row.state->set_text(host.translate(STATE_NAMES[state]));
		const godot::StringName state_type = GubbinsUiTheme::badge_type(STATE_ROLES[state]);
		// The same finding's new state eases in; a row that now shows another finding changes at once.
		restyle_badge(*row.state, state_type, colours_[STATE_ROLES[state]], themed(state_type), row.state_motion,
				same_finding && active_);
		// The moments it shows change with its state.
		row.meta->set_text(summary_text(**finding));
	}
	if (!same_advice) {
		write_rewrite(row, finding);
	}
	row.shown = finding;
	row.shown_state = state;
	row.shown_cost = cost_key;
	row.shown_wording = wording_;
	row.shown_advice = advice_;
}

GubbinsRewriteSource::Advice GubbinsFindingsView::advice_of(const godot::Ref<GubbinsFinding> &finding) const {
	return rewrites_.is_valid() ? rewrites_->advice_for(finding) : GubbinsRewriteSource::Advice{};
}

void GubbinsFindingsView::write_rewrite(Row &row, const godot::Ref<GubbinsFinding> &finding) {
	row.rewrite->set_visible(advice_of(finding).state == GubbinsRewriteSource::AdviceState::READY);
}

void GubbinsFindingsView::show_advice() {
	using Advised = GubbinsRewriteSource::AdviceState;
	detail_advice_ = advice_;
	if (detail_finding_.is_null()) {
		return;
	}
	const GubbinsHost &host = *host_.ptr();
	const GubbinsRewriteSource::Advice advice = advice_of(detail_finding_);
	AdviceDetail &shown = detail_.advice;
	shown.box->set_visible(advice.state != Advised::NONE);
	godot::String summary;
	switch (advice.state) {
		case Advised::NONE:
			break;
		case Advised::GATHERING:
			summary = host.translate("The hot paths of this finding are being measured.");
			break;
		case Advised::READY:
		case Advised::NOT_WORTH_IT:
			add_line(summary, host.translate("Recommended:"), advice.recommended);
			add_line(summary, host.translate("Strength:"), advice.strength);
			add_line(summary, host.translate("Hot path:"), advice.hot_path);
			add_line(summary, host.translate("Expected gain:"), advice.gain);
			break;
		case Advised::UNKNOWN:
			summary = advice.reason;
			break;
	}
	shown.summary->set_text(summary);
	const bool stands = advice.state == Advised::READY || advice.state == Advised::NOT_WORTH_IT;
	const std::array<const godot::PackedStringArray *, ADVICE_LISTS> lists{ &advice.steps, &advice.why_not,
		&advice.sources };
	for (std::size_t list = 0; list < lists.size(); ++list) {
		const bool given = stands && !lists[list]->is_empty();
		shown.headings[list]->set_visible(given);
		shown.lists[list].box->set_visible(given);
		if (given) {
			// The texts are the source's, in the host's language already. Only the steps have an order.
			write_list(shown.lists[list], *lists[list], list == ADVICE_STEPS);
		}
	}
}

godot::String GubbinsFindingsView::moment_text(const GubbinsFinding &finding, State state) const {
	const GubbinsHost &host = *host_.ptr();
	const auto at = [&host](const char *text, int64_t usec) {
		return whole(host.translate_filled(text, { { "time", clock_text(usec) } }));
	};
	switch (state) {
		case STATE_VERIFIED:
			return at("verified at {time}", finding.get_verified_usec());
		case STATE_RESOLVED:
			return at("resolved at {time}", finding.get_resolved_usec());
		case STATE_STANDING:
		case STATE_NONE:
			break;
	}
	return at("raised at {time}", finding.get_raised_usec());
}

godot::String GubbinsFindingsView::summary_text(const GubbinsFinding &finding) const {
	const GubbinsHost &host = *host_.ptr();
	const godot::Ref<GubbinsRule> rule = finding.get_rule();
	godot::PackedStringArray parts;
	if (rule.is_valid() && rule->costs_no_frame_time()) {
		parts.push_back(whole(host.translate("no frame time")));
	} else if (!finding.get_verdict().is_empty()) {
		// Longer than a narrow row, so it may break inside.
		parts.push_back(host.translate("Bound by:") + " " + finding.get_verdict());
	}
	if (rule.is_valid() && !rule->get_area().is_empty()) {
		parts.push_back(whole(host.translate(rule->get_area())));
	}
	parts.push_back(moment_text(finding, state_of(finding)));
	return godot::String(META_SEPARATOR).join(parts);
}

godot::String GubbinsFindingsView::meta_text(const GubbinsFinding &finding) const {
	const GubbinsHost &host = *host_.ptr();
	godot::PackedStringArray parts;
	parts.push_back(finding.get_rule_id());
	const godot::Ref<GubbinsRule> rule = finding.get_rule();
	if (rule.is_valid() && !rule->get_area().is_empty()) {
		parts.push_back(whole(host.translate(rule->get_area())));
	}
	const bool no_time = rule.is_valid() && rule->costs_no_frame_time();
	if (no_time) {
		parts.push_back(whole(host.translate("no frame time")));
	}
	parts.push_back(moment_text(finding, STATE_STANDING));
	if (finding.is_resolved()) {
		parts.push_back(moment_text(finding, STATE_RESOLVED));
	}
	if (finding.is_verified()) {
		parts.push_back(moment_text(finding, STATE_VERIFIED));
	}
	const godot::String verdict = finding.get_verdict();
	// What limits the frame says nothing of a finding that takes no time.
	if (!no_time && !verdict.is_empty()) {
		parts.push_back(whole(host.translate("Bound by:") + " " + verdict));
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
	show_advice();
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
		// In the rule's order, which has a figure beside what it is compared with.
		const godot::String expression = metrics[index];
		lines.push_back(figure_name(expression, host) + ": " + evidence_text(expression, evidence[expression], host));
	}
	lines.append_array(finding->get_places());
	detail_.evidence->set_text(godot::String("\n").join(lines));
	detail_.evidence_heading->set_visible(!lines.is_empty());
	detail_.evidence->set_visible(!lines.is_empty());

	detail_.texts[SECTION_MEANING]->set_text(known ? host.translate(godot::StringName(guidance->get_meaning())) :
													 host.translate("No guidance is installed for this rule."));
	if (known) {
		write_list(detail_.lists[SECTION_CAUSES], guidance_items(host, guidance->get_causes()), false);
		write_list(detail_.lists[SECTION_CHECKS], guidance_items(host, guidance->get_first_checks()), true);
		write_list(detail_.lists[SECTION_FIXES], guidance_fix_items(host, guidance->get_fixes()), true);
	}
	detail_.texts[SECTION_VERIFY]->set_text(
			verified_in_words(host, known ? guidance->get_verify() : godot::String(),
					rule.is_valid() ? rule->get_trigger() : godot::String()));
	for (const Section section : { SECTION_CAUSES, SECTION_CHECKS, SECTION_FIXES }) {
		detail_.headings[section]->set_visible(known);
		detail_.lists[section].box->set_visible(known);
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
		colour_text(*button, "LinkButton", ROLE_ACCENT);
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
	// A selection that follows the last within moments (a key held down) changes at once.
	const uint64_t now = godot::Time::get_singleton()->get_ticks_msec();
	const bool ease = now - selected_at_msec_ >= REPEAT_MSEC;
	selected_at_msec_ = now;
	show_selection(ease);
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
	if (take(finding)) {
		// A rule listed while the view is shown opens its row; those read on showing are simply there.
		new_rules_.push_back(finding->get_rule_id());
	}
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

void GubbinsFindingsView::on_rewrite_pressed(int64_t row) {
	if (row >= 0 && static_cast<std::size_t>(row) < listed_.size()) {
		copy_rewrite_prompt(listed_[static_cast<std::size_t>(row)]);
	}
}

void GubbinsFindingsView::on_advice_changed(const godot::Ref<GubbinsFinding> &finding) {
	if (finding.is_null()) {
		return;
	}
	for (Row &row : rows_) {
		if (row.shown == finding) {
			write_rewrite(row, finding);
			break;
		}
	}
	if (detail_finding_ == finding) {
		show_advice();
	}
}

void GubbinsFindingsView::ensure_ready() {
	if (content_ == nullptr) {
		build();
	}
	if (host_.is_null()) {
		host_ = GubbinsHost::get_installed();
		colours_ = host_->role_colours();
	}
}

void GubbinsFindingsView::copy_prompt(const godot::Ref<GubbinsFinding> &finding) {
	if (!module_on_ || finding.is_null()) {
		return;
	}
	ensure_ready();
	copy_built(finding, GubbinsEvidence::gather(finding), builder_, SIGNAL_COPIED);
}

void GubbinsFindingsView::copy_rewrite_prompt(const godot::Ref<GubbinsFinding> &finding) {
	if (!module_on_ || finding.is_null()) {
		return;
	}
	ensure_ready();
	const GubbinsRewriteSource::Prepared prepared =
			rewrites_.is_valid() ? rewrites_->prepare(finding) : GubbinsRewriteSource::Prepared{};
	if (prepared.evidence.is_null() || prepared.builder.is_null()) {
		set_status(host_->translate("There is no rewrite advice for this finding, so no prompt was built."),
				ROLE_WARNING);
		return;
	}
	if (guidebook_.is_valid()) {
		prepared.builder->set_guidebook(guidebook_);
	}
	copy_built(finding, prepared.evidence, prepared.builder, SIGNAL_REWRITE_COPIED);
}

void GubbinsFindingsView::copy_built(const godot::Ref<GubbinsFinding> &finding,
		const godot::Ref<GubbinsEvidence> &evidence, const godot::Ref<GubbinsPromptBuilder> &builder,
		const char *signal) {
	const godot::Ref<GubbinsPrompt> prompt = builder->build(evidence);
	if (prompt.is_null()) {
		set_status(host_->translate("The prompt could not be built: no prompt template was found."), ROLE_BAD);
		return;
	}
	previewed_ = finding;
	previewed_signal_ = signal;
	if (read_setting(PROMPT_PREVIEW_SETTING, true)) {
		set_status(godot::String(), ROLE_TEXT_MUTED);
		// The preview builds the prompt again once a bundle is written, with what built it.
		get_preview()->set_builder(builder);
		get_preview()->open(evidence, prompt);
		return;
	}
	const godot::String text = prompt->get_text();
	const bool to_clipboard = copy_to_clipboard(text);
	set_status(to_clipboard ? host_->translate("Copied the prompt for an agent without a preview "
											   "(gubbins/prompt/preview is off).") :
							  host_->translate("This display has no clipboard: the prompt was not copied."),
			to_clipboard ? ROLE_GOOD : ROLE_WARNING);
	emit_signal(signal, finding, text, to_clipboard, false);
}

void GubbinsFindingsView::on_copied(const godot::String &text, bool to_clipboard) {
	set_status(to_clipboard ? host_->translate("Copied the prompt for an agent.") :
							  host_->translate("This display has no clipboard: the prompt was not copied."),
			to_clipboard ? ROLE_GOOD : ROLE_WARNING);
	emit_signal(previewed_signal_ != nullptr ? previewed_signal_ : SIGNAL_COPIED, previewed_, text, to_clipboard, true);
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
	godot::Button *control = hovered.copy;
	godot::String text;
	if (part == HOVER_SELECT) {
		control = hovered.select;
		const godot::Ref<GubbinsRule> rule = hovered.shown->get_rule();
		text = hovered.shown->get_rule_id() +
				(rule.is_valid() ? "\n" + raised_in_words(*host_.ptr(), rule->get_trigger()) : godot::String()) +
				"\n" + cost_help(**hovered.shown);
	} else if (part == HOVER_REWRITE) {
		control = hovered.rewrite;
		text = host_->translate("Build a prompt that asks a coding agent to rewrite this finding's hot path as advised, "
								"to see before it is copied.");
	} else {
		text = host_->translate("Build a prompt for a coding agent from this finding's evidence, to see before it is "
								"copied.");
	}
	// Where the host shows none, Godot's own tooltip shows the same text.
	control->set_tooltip_text(tooltip_.show(host_, text, control->get_global_rect()) ? godot::String() : text);
}

godot::String GubbinsFindingsView::cost_help(const GubbinsFinding &finding) const {
	const godot::Ref<GubbinsRule> rule = finding.get_rule();
	if (rule.is_valid() && rule->costs_no_frame_time()) {
		return host_->translate("Cost: none. This problem takes no time of a frame.");
	}
	if (std::isnan(finding.get_cost_ms())) {
		return host_->translate("Cost: not measured. Nothing tells how much time of a frame this problem takes.");
	}
	return state_of(finding) == STATE_STANDING ?
			host_->translate("Cost: the time of each frame that this problem takes over its limit.") :
			host_->translate("Cost: the last one that was measured before the problem was resolved.");
}

void GubbinsFindingsView::on_unhover() {
	tooltip_.hide();
}

void GubbinsFindingsView::on_row_entered(int64_t row) {
	if (row >= 0 && static_cast<std::size_t>(row) < rows_.size()) {
		rows_[static_cast<std::size_t>(row)].hover.hover(true);
	}
}

void GubbinsFindingsView::on_row_exited(int64_t row) {
	if (row >= 0 && static_cast<std::size_t>(row) < rows_.size()) {
		rows_[static_cast<std::size_t>(row)].hover.hover(false);
	}
}

void GubbinsFindingsView::on_action_hovered(int64_t row, int64_t part, bool hovered) {
	if (row >= 0 && static_cast<std::size_t>(row) < rows_.size()) {
		Row &over = rows_[static_cast<std::size_t>(row)];
		(part == HOVER_REWRITE ? over.rewrite_hover : over.copy_hover).hover(hovered);
	}
}

void GubbinsFindingsView::on_row_resized(int64_t row) {
	if (row >= 0 && static_cast<std::size_t>(row) < rows_.size()) {
		fit_slot(rows_[static_cast<std::size_t>(row)]);
	}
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
