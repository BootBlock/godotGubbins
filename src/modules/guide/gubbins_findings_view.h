#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/button_group.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/link_button.hpp>
#include <godot_cpp/classes/style_box.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/default_palette.h"
#include "core/gubbins_host.h"
#include "core/host_tooltip.h"
#include "core/ui_theme_slot.h"
#include "modules/diagnose/gubbins_diagnosis.h"
#include "modules/diagnose/gubbins_finding.h"
#include "modules/guide/gubbins_guidance.h"
#include "modules/guide/gubbins_guidebook.h"
#include "modules/guide/gubbins_prompt_builder.h"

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
/// system's browser) and how the fix is verified.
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
	/// The preview it shows prompts in, made at its first use.
	GubbinsPromptPreview *get_preview();
	/// What its status line says (a copy made without the preview, or a prompt that could not be built).
	godot::String get_status() const;

private:
	/// A finding's place in the list: standing, then resolved, then verified.
	enum State : std::uint8_t { STATE_STANDING, STATE_RESOLVED, STATE_VERIFIED, STATE_NONE };
	/// The part of a row a tooltip is for.
	enum HoverPart : std::uint8_t { HOVER_SELECT, HOVER_COPY };

	/// One row of the pool and what it shows now, so a row is written only when that changes.
	struct Row {
		godot::PanelContainer *box = nullptr;
		godot::Label *severity = nullptr;
		godot::Button *select = nullptr;
		godot::Label *cost = nullptr;
		godot::Label *state = nullptr;
		godot::Button *copy = nullptr;
		/// The finding's metadata: its rule, area, moments, evidence and verdict.
		godot::Label *meta = nullptr;
		godot::Ref<GubbinsFinding> shown;
		State shown_state = STATE_NONE;
		int64_t shown_cost = 0;
		uint64_t shown_wording = 0;
	};

	/// The sections of the guidance shown, each a heading and a text (the links are apart).
	static constexpr std::size_t SECTIONS = 5;

	/// The guidance below the list.
	struct Detail {
		godot::Label *hint = nullptr;
		godot::VBoxContainer *body = nullptr;
		godot::Label *title = nullptr;
		/// The selected finding's metadata, as its row shows it.
		godot::Label *meta = nullptr;
		/// The evidence captured when it was raised: its heading and one line a metric.
		godot::Label *evidence_heading = nullptr;
		godot::Label *evidence = nullptr;
		/// Each section's heading and text, in `SECTIONS` order.
		std::array<godot::Label *, SECTIONS> headings{};
		std::array<godot::Label *, SECTIONS> texts{};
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
	Row &add_row();
	void read_host();
	/// Writes every text of its own again (a new host, language or theme), then its rows and detail.
	void reword();
	/// Takes `finding` into the list: a new rule's row, or its rule's row when it is the newer finding.
	void take(const godot::Ref<GubbinsFinding> &finding);
	/// Reads the diagnosis's standing and watched findings into the list (on showing, or a new diagnosis).
	void resync();
	/// Orders the list and brings the rows and the detail up to date.
	void refresh();
	void write_row(Row &row, const godot::Ref<GubbinsFinding> &finding);
	/// The metadata line of `finding`: its rule and area, when it was raised, resolved and verified, how many values
	/// of evidence it captured, and its "Bound by" verdict.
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
	/// The guidebook in force: its own, else the shared one.
	godot::Ref<GubbinsGuidebook> guidebook() const;
	void set_status(const godot::String &text, PaletteRole role);

	void on_finding(const godot::Ref<GubbinsFinding> &finding);
	void on_costs_changed();
	void on_host_changed();
	void on_select_pressed(int64_t row);
	void on_copy_pressed(int64_t row);
	void on_hover(int64_t row, int64_t part);
	void on_unhover();
	void on_copied(const godot::String &text, bool to_clipboard);
	void on_content_resized();

	godot::Ref<GubbinsDiagnosis> diagnosis_;
	godot::Ref<GubbinsDiagnosis> own_;
	godot::Ref<GubbinsDiagnosis> shown_;
	godot::Ref<GubbinsGuidebook> guidebook_;
	godot::Ref<GubbinsHost> host_;
	godot::Ref<GubbinsPromptBuilder> builder_;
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
	Detail detail_;
	GubbinsPromptPreview *preview_ = nullptr;
	/// The finding whose prompt the preview shows.
	godot::Ref<GubbinsFinding> previewed_;
	HostTooltip tooltip_;
	UiThemeSlot theme_;

	/// Changes whenever the texts must be written again (the host, its language or the theme changed).
	uint64_t wording_ = 1;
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
