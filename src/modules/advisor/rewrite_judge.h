#pragma once

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/resource_packs.h"
#include "modules/advisor/gubbins_advice.h"
#include "modules/advisor/gubbins_calibration.h"
#include "modules/advisor/gubbins_rewrite_rule.h"
#include "modules/advisor/logic/path_proof.h"
#include "modules/advisor/logic/sentence.h"
#include "modules/advisor/logic/static_read.h"
#include "modules/advisor/logic/verdict.h"

namespace gubbins {

class GubbinsHost;

/// One hot path to judge: its cost scope's name, its place in the source where that is known, and what is known of it.
struct HotPathReading {
	std::string name;
	std::string script_path;
	advisor::LineRange lines;
	/// The marks of its source, or nothing where it was not read.
	std::optional<advisor::Marks> marks;
	/// The source of those lines, cut from the text that the marks were counted in, and the calls in it that were not
	/// read (`advisor::unread_text`).
	std::string source_lines;
	std::string unread;
	/// What that source is proven to allow, or null where it was not read, and why types are missing for it.
	std::shared_ptr<advisor::PathProof> proof;
	advisor::TypeGap types = advisor::TypeGap::NONE;
	/// What its scope notes there.
	advisor::ScopeNotes notes;
	/// The other metrics known, by id: any of `hot.*`, and any that stands in for a mark or a host's budget.
	std::vector<std::pair<std::string, double>> figures;
	/// Where its figures and its marks come from.
	std::vector<advisor::Sentence> sources;
};

/// The rewrite rules, the calibration and the host's budgets at work on one hot path at a time: it reads the packs (the
/// core one, then those of `gubbins/advisor/packs`, with the overrides of `gubbins/advisor/overrides`) at the first
/// judgement and keeps them until `reload`.
class RewriteJudge {
public:
	/// The advice on `reading`, by the budgets of `host`. A figure no rule and no vocabulary knows is reported.
	godot::Ref<GubbinsAdvice> judge(const HotPathReading &reading, const GubbinsHost &host);

	/// Begins to read the packs on other threads, for a judgement that comes soon.
	void load_ahead();
	/// Lets go of what was read, where no judgement comes. What nobody takes before the engine ends is reported as a leak.
	void drop_ahead() { ahead_.clear(); }
	/// Reads the packs, or its own rules, and the calibration again at the next judgement.
	void reload() { loaded_ = false; }
	/// The rules it judges by in place of the packs (none: the packs).
	void set_rules(const godot::TypedArray<GubbinsRewriteRule> &rules);
	const godot::TypedArray<GubbinsRewriteRule> &rules() const { return own_rules_; }
	/// The calibration in place of the shipped one (null: the shipped one).
	void set_calibration(const godot::Ref<GubbinsCalibration> &calibration);
	const godot::Ref<GubbinsCalibration> &calibration() const { return own_calibration_; }

	/// The ids of the rules loaded, in their order, and each fault of the load, one line each.
	godot::PackedStringArray rule_ids();
	godot::PackedStringArray problems();

private:
	void ensure_loaded();

	godot::TypedArray<GubbinsRewriteRule> own_rules_;
	godot::Ref<GubbinsCalibration> own_calibration_;
	advisor::RewriteRules rules_;
	std::vector<advisor::CalibrationEntry> calibration_;
	godot::PackedStringArray problems_;
	/// The files of the packs, until they are judged by.
	PacksAhead ahead_;
	bool loaded_ = false;
};

} // namespace gubbins
