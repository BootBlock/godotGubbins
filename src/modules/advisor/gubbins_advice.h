#pragma once

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/binder_common.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "modules/advisor/logic/rewrite_target.h"
#include "modules/advisor/logic/sentence.h"
#include "modules/advisor/logic/static_read.h"
#include "modules/advisor/logic/verdict.h"

namespace gubbins {

/// The advice on one hot path: where it is, what to do about it and how strongly, the steps to take first, why each
/// other rewrite was not chosen, what it gains, and what it all rests on. Every text is in the host's language as it is
/// asked for. The advisor makes it; it never changes.
class GubbinsAdvice : public godot::RefCounted {
	GDCLASS(GubbinsAdvice, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// The target of an advice that nothing is worth doing (`get_target`).
	static constexpr int64_t NO_TARGET = -1;

	/// How strongly the change is advised. The same order as `advisor::Strength`.
	enum Strength {
		STRENGTH_NOT_WORTH_IT = static_cast<int>(advisor::Strength::NOT_WORTH_IT),
		STRENGTH_MAYBE = static_cast<int>(advisor::Strength::MAYBE),
		STRENGTH_STRONG = static_cast<int>(advisor::Strength::STRONG),
		/// Nothing is advised, and nothing shows that no change is worth it: `get_why` says what was not read or measured.
		STRENGTH_NOT_KNOWN = static_cast<int>(advisor::Strength::NOT_KNOWN),
	};

	/// A rule as the advice names it, with the text that goes with it.
	struct NamedRule {
		std::string id;
		std::string title;
		advisor::Target target = advisor::Target::DO_LESS_WORK;
		advisor::Step step = advisor::Step::NONE;
		std::string guidance_id;
		advisor::Sentence text;
	};

	/// What an advice holds, as the judge fills it in.
	struct Content {
		/// The hot path: its scope's name and, where its source is known, its script and lines.
		std::string hot_path;
		std::string script_path;
		advisor::LineRange lines;
		/// The source of those lines as it was read for this advice, or empty where it was not.
		std::string source_lines;
		/// Each metric it was judged over, with its value (NAN where not measured), in the vocabulary's order.
		std::vector<std::pair<std::string, double>> figures;
		/// What is advised, with why; or nothing, and then `why` alone says why.
		std::optional<NamedRule> recommended;
		advisor::Sentence why;
		advisor::Strength strength = advisor::Strength::NOT_WORTH_IT;
		double confidence = std::numeric_limits<double>::quiet_NaN();
		std::vector<NamedRule> steps;
		std::vector<NamedRule> lost;
		advisor::Sentence gain;
		std::vector<advisor::Sentence> sources;
	};

	/// Native: the advice that holds `held`.
	static godot::Ref<GubbinsAdvice> of(Content held);
	const Content &content() const { return content_; }

	/// Its cost scope's name, and where it is in the source (an empty path and 0 where that is not known).
	godot::String get_hot_path() const;
	godot::String get_script_path() const;
	int64_t get_first_line() const { return has_place() ? static_cast<int64_t>(content_.lines.first) : 0; }
	int64_t get_last_line() const { return has_place() ? static_cast<int64_t>(content_.lines.last) : 0; }
	/// The hot path in one line: its name, its script and its lines.
	godot::String get_place() const;

	/// Whether anything is worth doing: with false there is no target and nothing to write a prompt for.
	bool has_rewrite() const { return content_.recommended.has_value(); }
	/// What is advised: a `GubbinsRewriteRule.Target`, or `NO_TARGET`.
	int64_t get_target() const;
	/// The title of what is advised, its rule's id and the id of the guidance that says what it costs (empty for none).
	godot::String get_recommended() const;
	godot::String get_rule_id() const;
	godot::StringName get_guidance_id() const;
	/// Why it is advised, or why nothing is.
	godot::String get_why() const;
	Strength get_strength() const { return static_cast<Strength>(content_.strength); }
	godot::String get_strength_text() const;
	/// How sure the advice is, from 0 to 1 (NAN where nothing is advised), and as a text.
	double get_confidence() const { return content_.confidence; }
	godot::String get_confidence_text() const;

	/// The steps to take first, in order: their names (`cache`), and each with why.
	godot::PackedStringArray get_step_names() const;
	godot::PackedStringArray get_steps() const;
	/// Each other rewrite with why it was not chosen.
	godot::PackedStringArray get_why_not() const;
	/// What it saves a frame: a range only where a calibration fits, else that it is not yet measured.
	godot::String get_gain() const;
	/// What it rests on, and what it could not read.
	godot::PackedStringArray get_sources() const;
	/// Each metric it was judged over, by id (`hot.unseen`, `static.nested_same`); NAN where it is not measured.
	godot::Dictionary get_figures() const;

	/// All of it as plain data, as an evidence bundle writes it: an unmeasured value is null.
	godot::Dictionary to_dictionary() const;

private:
	/// Whether its place in the source is known.
	bool has_place() const { return !content_.script_path.empty(); }

	Content content_;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsAdvice::Strength);
