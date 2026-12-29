#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/button_group.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/link_button.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/scroll_container.hpp>
#include <godot_cpp/classes/style_box.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/classes/v_split_container.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/default_palette.h"
#include "core/gubbins_host.h"
#include "core/host_tooltip.h"
#include "core/ui_theme_slot.h"
#include "modules/diagnose/gubbins_diagnosis.h"
#include "modules/diagnose/gubbins_finding.h"
#include "modules/guide/eased_layer.h"
#include "modules/guide/gubbins_guidance.h"
#include "modules/guide/gubbins_guidebook.h"
#include "modules/guide/gubbins_prompt_builder.h"
#include "modules/guide/gubbins_rewrite_source.h"

namespace gubbins {

class GubbinsPromptPreview;

/// The findings of a `GubbinsDiagnosis` and their guidance: a native `Control` a game puts in a window, scene or theme
/// of its own, as it does `GubbinsPanelView`. Each finding is a row: its severity, its rule's title, what it costs a
/// frame and its state (standing, resolved or verified), with **Copy prompt for an agent**, over a line of its
/// metadata: its rule and area, when it was raised, resolved and verified, how many values of evidence it captured, and
/// the "Bound by" verdict as it was raised. Standing findings come first, then resolved ones, then verified ones;
/// within each, the costliest first (one with no cost last). One row a rule: a finding raised again takes its rule's
/// row. Selecting a row shows its guidance below the list: what it means, the likely causes, what to check first, the
/// fixes with their trade-offs, the evidence captured when it was raised, the documentation (links that open in the
/// system's browser) and how the fix is verified. The list takes the height of its rows, up to half the view, and the
/// guidance the rest; the split between them can be dragged.
///
/// **Its motion.** A row's hover and selection, a ghost button's hover, a state badge's change of colour and a new
/// finding's row ease out (`motion.h`), each on a tween of its own node that ends when the change does; with the host's
/// `motion` reduced, the movement goes and the short fades stay or jump. Selections that follow each other within
/// 150 ms (a key held down) change at once. Hidden or out of the tree, every change in motion jumps to its end.
///
/// It is built of standard controls (buttons, labels, scroll containers), so it is clickable, scrollable, reachable
/// by keyboard and styled by the theme the host picks (`GubbinsHost.suite_theme`); the colours it sets are the host's
/// palette roles, its tooltips go through the host's `show_tooltip` (Godot's own where the host shows none), and every
/// text passes the host's `translate`.
///
/// **The diagnosis.** A game that runs a diagnosis of its own gives it (`diagnosis`); without one, the view makes its
/// own (the project's rule packs, live figures) the first time it is shown and keeps it. Either way the view holds it
/// (`GubbinsDiagnosis.acquire`) only while shown, as a board holds what it shows, and lets go when hidden.
///
/// **Its cost.** It updates only when the diagnosis says something changed (`finding_raised`, `finding_resolved`,
/// `finding_verified`, `costs_changed`): it never processes a frame. Its rows are a pool, made as the list first
/// grows and reused, never freed; a row whose finding, state, cost and language are as shown is not written. Hidden,
/// out of the tree, or with the guide module off, it does nothing at all: no diagnosis held, no signal listened to,
/// and (with the module off) no control ever made. Shown again, it reads the diagnosis's findings once and goes on.
///
/// **Copy prompt for an agent** gathers the finding's evidence (`GubbinsEvidence.gather`), builds the prompt
/// (`GubbinsPromptBuilder`) and shows it in the preview (`GubbinsPromptPreview`) before anything is copied; with the
/// Project Setting `gubbins/prompt/preview` off it copies at once and says so in its status line.
///
/// **Rewrite advice.** Where a module that advises runs (`GubbinsRewriteSource`), the view has it watch the diagnosis
/// while it is shown. A finding whose advice stands has a second action, **Copy rewrite prompt**, which takes the same
/// way through the preview, and the selected finding's advice stands above its guidance: what is recommended first,
/// then the steps before it, why each other rewrite was not chosen, and what the advice rests on. The view asks for a
/// finding's advice again only when the source says it changed (`advice_changed`). With no source it shows none of this.
class GubbinsFindingsView : public godot::Control {
	GDCLASS(GubbinsFindingsView, godot::Control)

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	GubbinsFindingsView();
	~GubbinsFindingsView() override;

	godot::Vector2 _get_minimum_size() const override;

	/// The diagnosis it shows, given by the game; null (the default) has the view make its own.
	void set_diagnosis(const godot::Ref<GubbinsDiagnosis> &diagnosis);
	godot::Ref<GubbinsDiagnosis> get_diagnosis() const { return diagnosis_; }
	/// The diagnosis it shows now: the one given, or its own (null before it is first shown).
	godot::Ref<GubbinsDiagnosis> get_shown_diagnosis() const { return shown_; }

	/// Where it reads each finding's guidance (null: the shared guidebook). The prompts it builds read the same.
	void set_guidebook(const godot::Ref<GubbinsGuidebook> &guidebook);
	godot::Ref<GubbinsGuidebook> get_guidebook() const { return guidebook_; }

	/// Whether it draws its own background (off when its host window draws one).
	void set_show_background(bool show);
	bool get_show_background() const { return show_background_; }

	/// Whether it is shown and working.
	bool is_active() const { return active_; }
	/// How many times it has brought its rows up to date since it was made: never while hidden.
	int64_t get_refresh_count() const { return refreshes_; }
	/// The rows it has made, shown or not: the pool grows to the most findings shown at once and never shrinks.
	int64_t get_pool_size() const { return static_cast<int64_t>(rows_.size()); }

	/// The findings shown, in their rows' order.
	godot::TypedArray<GubbinsFinding> get_shown_findings() const;
	/// Selects the row of `finding`'s rule and shows its guidance (null: none).
	void select_finding(const godot::Ref<GubbinsFinding> &finding);
	godot::Ref<GubbinsFinding> get_selected_finding() const;
	/// The guidance shown for the selected finding, or null (none selected, or its rule names none it knows).
	godot::Ref<GubbinsGuidance> get_shown_guidance() const { return shown_guidance_; }

	/// "Copy prompt for an agent" for `finding`: previewed first unless `gubbins/prompt/preview` is off.
	void copy_prompt(const godot::Ref<GubbinsFinding> &finding);
	/// "Copy rewrite prompt" for `finding`, the same way. While the finding's advice is not ready (or the view is not
	/// shown, so nothing advises for it) it only says so in the status line.
	void copy_rewrite_prompt(const godot::Ref<GubbinsFinding> &finding);
	/// The preview it shows prompts in, made at its first use.
	GubbinsPromptPreview *get_preview();
	/// What its status line says (a copy made without the preview, or a prompt that could not be built).
	godot::String get_status() const;

private:
	/// A finding's place in the list: standing, then resolved, then verified.
	enum State : std::uint8_t { STATE_STANDING, STATE_RESOLVED, STATE_VERIFIED, STATE_NONE };
	/// The part of a row a tooltip is for.
	enum HoverPart : std::uint8_t { HOVER_SELECT, HOVER_COPY, HOVER_REWRITE };

	/// One row of the pool and what it shows now, so a row is written only when that changes.
	struct Row {
		/// The row's place in the list, whose height a new finding's row eases open.
		godot::Control *slot = nullptr;
		/// The row itself: its rest surface, the layers it eases in over it, and its lines.
		godot::PanelContainer *box = nullptr;
		EasedLayer hover;
		EasedLayer selected;
		/// The whole row, as one button: it selects the finding, and takes the keyboard's focus.
		godot::Button *select = nullptr;
		godot::Label *severity = nullptr;
		godot::Label *title = nullptr;
		/// The cost's figure and its unit, apart so the figure aligns and the unit stays quiet.
		godot::Label *cost = nullptr;
		godot::Label *unit = nullptr;
		godot::Label *state = nullptr;
		/// The finding's metadata: its rule, area, moments, evidence and verdict, on one line.
		godot::Label *meta = nullptr;
		godot::Button *copy = nullptr;
		/// Shown only while the finding's rewrite advice is ready.
		godot::Button *rewrite = nullptr;
		EasedLayer copy_hover;
		EasedLayer rewrite_hover;
		godot::Ref<godot::Tween> severity_motion;
		godot::Ref<godot::Tween> state_motion;
		godot::Ref<godot::Tween> reveal_fade;
		godot::Ref<godot::Tween> reveal_height;
		/// How much of the row's height its slot shows: 1 at rest, from 0 while a new finding's row opens.
		double reveal = 1.0;
		godot::Ref<GubbinsFinding> shown;
		State shown_state = STATE_NONE;
		int64_t shown_cost = 0;
		uint64_t shown_wording = 0;
		uint64_t shown_advice = 0;
	};

	/// A list of the guidance: one line an item, its mark (a bullet or a number) hanging in a column of its own.
	struct BulletList {
		godot::VBoxContainer *box = nullptr;
		/// Each item's line, its mark and its text: a pool that grows to the longest list shown and never shrinks.
		std::vector<std::array<godot::Label *, 2>> items;
		std::vector<godot::HBoxContainer *> lines;
	};

	/// The sections of the guidance shown, each a heading and a text or a list (the links are apart).
	static constexpr std::size_t SECTIONS = 5;

	/// The parts of the rewrite advice that are lists, each under a heading.
	static constexpr std::size_t ADVICE_LISTS = 3;

	/// The rewrite advice of the selected finding, above its guidance.
	struct AdviceDetail {
		godot::VBoxContainer *box = nullptr;
		godot::Label *heading = nullptr;
		/// What is recommended; or that the hot paths are being measured, or why there is no advice.
		godot::Label *summary = nullptr;
		std::array<godot::Label *, ADVICE_LISTS> headings{};
		std::array<BulletList, ADVICE_LISTS> lists{};
	};

	/// The guidance below the list.
	struct Detail {
		godot::Label *hint = nullptr;
		godot::VBoxContainer *body = nullptr;
		/// The title and the metadata line under it, close together.
		godot::VBoxContainer *head = nullptr;
		godot::Label *title = nullptr;
		/// The selected finding's metadata, as its row shows it.
		godot::Label *meta = nullptr;
		AdviceDetail advice;
		/// The evidence captured when it was raised: its heading and one line a metric.
		godot::Label *evidence_heading = nullptr;
		godot::Label *evidence = nullptr;
		/// Each section's heading, and its text (a prose section) or its list (a list section), in `SECTIONS` order.
		std::array<godot::Label *, SECTIONS> headings{};
		std::array<godot::Label *, SECTIONS> texts{};
		std::array<BulletList, SECTIONS> lists{};
		godot::Label *links_heading = nullptr;
		godot::VBoxContainer *links = nullptr;
		std::vector<godot::LinkButton *> link_pool;
	};

	static State state_of(const GubbinsFinding &finding);
	/// Whether `first` is listed before `second`.
	static bool listed_before(const godot::Ref<GubbinsFinding> &first, const godot::Ref<GubbinsFinding> &second);

	void update_activity(bool leaving = false);
	void start();
	void stop();
	void build();
	/// Makes the labels of the rewrite advice in `parent`.
	void build_advice(godot::VBoxContainer &parent);
	Row &add_row();
	/// Makes an action of the row at `index` in `parent`: a quiet button that calls `pressed`, whose hover is `hover`.
	godot::Button *add_action(godot::Control &parent, EasedLayer &hover, const godot::String &name, HoverPart part,
			const godot::Callable &pressed, int64_t index);
	/// Writes `items` into `list`, each after its bullet or (when `numbered`) its number; "None given." for none.
	void write_list(BulletList &list, const godot::PackedStringArray &items, bool numbered);
	/// Colours the marks and texts that `list` has so far, as `write_list` colours a new one.
	void colour_list(const BulletList &list);
	void read_host();
	/// Writes every text of its own again (a new host, language or theme), then its rows and detail.
	void reword();
	/// Takes `finding` into the list: a new rule's row, or its rule's row when it is the newer finding. Answers whether
	/// it listed a new rule.
	bool take(const godot::Ref<GubbinsFinding> &finding);
	/// Reads the diagnosis's standing and watched findings into the list (on showing, or a new diagnosis).
	void resync();
	/// Orders the list and brings the rows and the detail up to date.
	void refresh();
	void write_row(Row &row, const godot::Ref<GubbinsFinding> &finding);
	/// Shows the selection on the rows: the selected one pressed, its layer eased in when `ease`, the rest eased out.
	void show_selection(bool ease);
	/// Eases the row at `index` open: its height from none and its fade in.
	void reveal_row(std::size_t index);
	/// Sets how much of the row at `index` its slot shows (a step of `reveal_row`'s easing).
	void set_reveal(double share, int64_t index);
	/// Sizes the slot of `row` to its share of the row's height.
	void fit_slot(Row &row);
	/// Sizes the list to its rows, up to half the view, so the guidance takes the rest.
	void fit_list();
	/// Runs every change in motion to its end at once (hidden, or out of the tree).
	void finish_motion_all();
	/// Colours `control`'s text `role`'s colour, unless the theme the view wears colours `type` itself.
	void colour_text(godot::Control &control, const godot::StringName &type, PaletteRole role);
	/// Whether the theme the view wears gives `type` a text colour of its own.
	bool themed(const godot::StringName &type) const;
	/// When `finding` came to `state`: "raised at 0:05.1".
	godot::String moment_text(const GubbinsFinding &finding, State state) const;
	/// The second line of a finding's row: what limits the frame, or that the finding takes no time of it, its area, and
	/// when it came to its state. The detail tells the rest.
	godot::String summary_text(const GubbinsFinding &finding) const;
	/// What the cost of `finding` means, for the tooltip of its row.
	godot::String cost_help(const GubbinsFinding &finding) const;
	/// The metadata line of `finding`: its rule and area, when it was raised, resolved and verified, and its
	/// "Bound by" verdict.
	godot::String meta_text(const GubbinsFinding &finding) const;
	/// Gives the suite's theme to the view (unless the game gave it one); answers whether its theme changed.
	bool apply_theme();
	/// Reads its theme's `panel` style box and places its content inside that box's content margins.
	void place_content();
	/// Lets a theme the game gave the view reach its preview, which takes the host's otherwise.
	void share_theme();
	/// Gives the view the host's theme again once a theme change has reached its children.
	void retheme();
	void show_detail();
	/// Writes the metadata line of the finding the detail shows.
	void write_detail_meta();
	/// The rewrite advice on `finding` now: of the state `NONE` where nothing advises.
	GubbinsRewriteSource::Advice advice_of(const godot::Ref<GubbinsFinding> &finding) const;
	/// Shows the row's rewrite action only while the advice on `finding` is ready.
	void write_rewrite(Row &row, const godot::Ref<GubbinsFinding> &finding);
	/// Writes the rewrite advice of the finding the detail shows.
	void show_advice();
	/// Makes the controls and reads the host, for a prompt copied before the view was ever shown.
	void ensure_ready();
	/// Builds the prompt of `evidence`, then previews it, or copies it at once with the preview off; `signal` is what
	/// the view emits once it is copied.
	void copy_built(const godot::Ref<GubbinsFinding> &finding, const godot::Ref<GubbinsEvidence> &evidence,
			const godot::Ref<GubbinsPromptBuilder> &builder, const char *signal);
	/// The guidebook in force: its own, else the shared one.
	godot::Ref<GubbinsGuidebook> guidebook() const;
	void set_status(const godot::String &text, PaletteRole role);

	void on_finding(const godot::Ref<GubbinsFinding> &finding);
	void on_costs_changed();
	void on_host_changed();
	void on_select_pressed(int64_t row);
	void on_copy_pressed(int64_t row);
	void on_rewrite_pressed(int64_t row);
	void on_advice_changed(const godot::Ref<GubbinsFinding> &finding);
	void on_hover(int64_t row, int64_t part);
	void on_unhover();
	void on_row_entered(int64_t row);
	void on_row_exited(int64_t row);
	void on_action_hovered(int64_t row, int64_t part, bool hovered);
	void on_row_resized(int64_t row);
	void on_copied(const godot::String &text, bool to_clipboard);
	void on_content_resized();

	godot::Ref<GubbinsDiagnosis> diagnosis_;
	godot::Ref<GubbinsDiagnosis> own_;
	godot::Ref<GubbinsDiagnosis> shown_;
	godot::Ref<GubbinsGuidebook> guidebook_;
	godot::Ref<GubbinsHost> host_;
	godot::Ref<GubbinsPromptBuilder> builder_;
	/// What advises on rewrites while the view is shown, or null.
	godot::Ref<GubbinsRewriteSource> rewrites_;
	std::array<godot::Color, ROLE_MAX> colours_{};

	/// The findings listed, one a rule, in their rows' order after each refresh.
	std::vector<godot::Ref<GubbinsFinding>> listed_;
	std::vector<Row> rows_;
	godot::Ref<godot::ButtonGroup> select_group_;
	godot::String selected_rule_;
	godot::Ref<GubbinsFinding> detail_finding_;
	/// The state `detail_finding_` had when its metadata line was written.
	State detail_state_ = STATE_STANDING;
	godot::Ref<GubbinsGuidance> shown_guidance_;

	godot::VBoxContainer *content_ = nullptr;
	godot::Label *status_ = nullptr;
	godot::Label *empty_ = nullptr;
	godot::VBoxContainer *list_ = nullptr;
	godot::VSplitContainer *split_ = nullptr;
	godot::ScrollContainer *list_pane_ = nullptr;
	Detail detail_;
	/// The rules newly listed since the last refresh, whose rows ease open there.
	std::vector<godot::String> new_rules_;
	/// When the selection last changed (`Time.get_ticks_msec`), so one that follows within 150 ms changes at once.
	uint64_t selected_at_msec_ = 0;
	GubbinsPromptPreview *preview_ = nullptr;
	/// The finding whose prompt the preview shows.
	godot::Ref<GubbinsFinding> previewed_;
	/// What it emits once the prompt shown is copied.
	const char *previewed_signal_ = nullptr;
	HostTooltip tooltip_;
	UiThemeSlot theme_;

	/// Changes whenever the texts must be written again (the host, its language or the theme changed).
	uint64_t wording_ = 1;
	/// Changes each time the view is shown, since advice may have changed while it did not listen; the advice the
	/// detail shows was read at `detail_advice_`.
	uint64_t advice_ = 1;
	uint64_t detail_advice_ = 0;
	int64_t refreshes_ = 0;
	PaletteRole status_role_ = ROLE_TEXT_MUTED;
	bool module_on_ = false;
	bool active_ = false;
	bool holding_ = false;
	bool show_background_ = true;
	/// Set while it gives itself the host's theme, so the theme change that makes rewords once, after.
	bool theming_self_ = false;
	/// The theme's `panel` style box for the view (null: a flat background), and its content margins by side.
	godot::Ref<godot::StyleBox> frame_;
	std::array<float, 4> margins_{};
	/// Set while a `retheme` waits for the end of the frame's theme change.
	bool retheme_due_ = false;
	/// Set until its texts are first written, and when the host, language or theme changed while hidden, so it rewords
	/// when next shown.
	bool reword_due_ = true;
};

} // namespace gubbins
