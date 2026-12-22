#pragma once

#include <array>

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/confirmation_dialog.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/system_font.hpp>
#include <godot_cpp/classes/text_edit.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/default_palette.h"
#include "core/gubbins_host.h"
#include "core/ui_theme_slot.h"
#include "modules/guide/gubbins_evidence.h"
#include "modules/guide/gubbins_evidence_writer.h"
#include "modules/guide/gubbins_prompt_builder.h"

namespace gubbins {

/// The preview of "Copy prompt for an agent": a dialog that shows the exact text that will be copied (read-only,
/// scrollable, in a monospace font unless the theme gives the `GubbinsPromptText` type variation a font of its own),
/// its size in characters, the approximate token count, what was redacted (each kind's count), what was cut to fit
/// the size cap and whether it was cut short. Its Copy button hands that text, and only that text, to the clipboard
/// (`copied`); nothing reaches the clipboard from a finding without it unless the Project Setting
/// `gubbins/prompt/preview` is off.
///
/// **Export the evidence bundle** writes the finding's bundle through a `GubbinsEvidenceWriter` (on the engine's worker
/// threads, so no frame waits on the disk); once it is written the prompt is built again and names the bundle's file,
/// and if it fails the dialog says why and the prompt stays as it was. Every text passes the host's `translate`, and
/// its colours are the host's palette roles. The findings view makes one when it first needs it and reuses it.
///
/// The size, the redactions and the cut are grouped on a card above the text, each after its name. Copy is the
/// dialog's one primary button. Embedded in the game's window, the dialog's content fades in and grows from 97 per
/// cent as it opens (`motion.h`; only the fade with reduced motion); a window of its own opens as the system opens it.
class GubbinsPromptPreview : public godot::ConfirmationDialog {
	GDCLASS(GubbinsPromptPreview, godot::ConfirmationDialog)

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	/// The theme type variation of the prompt's text, for a theme that gives it a font of its own.
	static constexpr const char *TEXT_VARIATION = "GubbinsPromptText";

	/// Shows `prompt`, built from `evidence`, and pops the dialog up. With the guide module off, or either null, it does
	/// nothing.
	void open(const godot::Ref<GubbinsEvidence> &evidence, const godot::Ref<GubbinsPrompt> &prompt);

	/// What builds the prompt again once an evidence bundle is written (null: a builder of its own, with the defaults).
	void set_builder(const godot::Ref<GubbinsPromptBuilder> &builder) { builder_ = builder; }
	godot::Ref<GubbinsPromptBuilder> get_builder() const { return builder_; }

	/// Whether it leaves its theme to its parent's: a findings view sets this while it wears a theme the game gave it,
	/// so that theme reaches its preview too. Otherwise it takes the host's when opened.
	void set_theme_inherited(bool inherited);

	godot::Ref<GubbinsEvidence> get_evidence() const { return evidence_; }
	/// The prompt shown, which is what Copy copies.
	godot::Ref<GubbinsPrompt> get_prompt() const { return prompt_; }
	/// The text the dialog shows.
	godot::String get_shown_text() const;
	/// The summary lines it shows: the size, the redactions and the cut.
	godot::String get_size_text() const;
	godot::String get_redaction_text() const;
	godot::String get_cut_text() const;
	/// What it says of the evidence bundle (empty before an export).
	godot::String get_export_text() const;
	/// The button that exports the evidence bundle, as `get_ok_button` gives the Copy button.
	godot::Button *get_export_button();
	/// Whether a bundle it started is being written.
	bool is_exporting() const { return !exporting_.is_empty(); }

private:
	void ensure_built();
	/// Takes the host's theme, or leaves it to its parent's.
	void apply_theme();
	/// Follows the host's colours and theme while the dialog is open.
	void on_host_changed();
	/// Takes the host's theme again once a theme change has reached its children.
	void retheme();
	/// Writes every text of its own, in the host's language, and its colours.
	void retext();
	void show_prompt();
	void apply_text_font();
	void set_export_status(const godot::String &text, PaletteRole role);
	/// Eases the content in as the dialog opens, when it is embedded in the game's window.
	void ease_open();
	/// Runs the opening's easing to its end at once.
	void finish_open();
	void on_confirmed();
	void on_export_pressed();
	void on_written(const godot::String &file_name, int64_t error);

	godot::Ref<GubbinsPromptBuilder> builder_;
	godot::Ref<GubbinsEvidenceWriter> writer_;
	godot::Ref<GubbinsEvidence> evidence_;
	godot::Ref<GubbinsPrompt> prompt_;
	godot::Ref<GubbinsHost> host_;
	UiThemeSlot theme_;
	bool theme_inherited_ = false;
	/// Set while it gives itself a theme, so the theme change that makes is not taken for the game's.
	bool theming_self_ = false;
	/// Set while a `retheme` waits for the end of the frame's theme change.
	bool retheme_due_ = false;
	std::array<godot::Color, ROLE_MAX> colours_{};
	godot::Ref<godot::SystemFont> monospace_;
	/// The file name of the bundle being written, or empty.
	godot::String exporting_;

	// Its controls, made at the first `open` and owned by the dialog.
	godot::VBoxContainer *content_ = nullptr;
	/// The names of the summary's facts, in the order of `size_`, `redactions_` and `cut_`.
	std::array<godot::Label *, 3> fact_names_{};
	godot::Label *size_ = nullptr;
	godot::Label *redactions_ = nullptr;
	godot::Label *cut_ = nullptr;
	godot::TextEdit *text_ = nullptr;
	godot::Button *export_ = nullptr;
	godot::Label *export_status_ = nullptr;
	PaletteRole export_role_ = ROLE_TEXT_MUTED;
	/// The opening's easing: the content's fade and growth, and the buttons' fade.
	godot::Ref<godot::Tween> open_fade_;
	godot::Ref<godot::Tween> open_scale_;
	godot::Ref<godot::Tween> buttons_fade_;
};

} // namespace gubbins
