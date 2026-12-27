#pragma once

#include <initializer_list>
#include <string_view>
#include <utility>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/gubbins_host.h"
#include "modules/guide/gubbins_guidance.h"
#include "modules/guide/logic/prompt.h"

namespace gubbins {

class GubbinsEvidence;

/// `text` as Markdown code.
godot::String markdown_code(const godot::String &text);

/// Writes a prompt's blocks as Markdown in the host's language, each with the label that names it when it is cut: what
/// the builder of every kind of prompt fills its template from, so a value, a reading and a label are worded one way.
class BlockWriter {
public:
	explicit BlockWriter(const GubbinsHost &host) : host_(host) {}

	const GubbinsHost &host() const { return host_; }

	godot::String tr(const char *text) const;
	godot::String tr(const godot::String &text) const;
	godot::String tr(const char *text, std::initializer_list<GubbinsHost::Placeholder> values) const;

	/// `number`, a value of the metric `id`, written as the figure catalogue writes it (its unit and precision), or as a
	/// bare number for a metric the catalogue does not know.
	godot::String value(const godot::String &id, double number) const;
	/// How the diagnosis read the metric `id` over its window (the live metrics' own map).
	godot::String reading(const godot::String &id) const;

	/// Adds the block of the placeholder `name`, its label (which only a cut notice writes) in the host's language.
	void add(std::string_view name, const godot::String &text);
	/// The blocks added so far, which it lets go of.
	std::vector<guide::PromptBlock> take() { return std::exchange(blocks_, {}); }

private:
	const GubbinsHost &host_;
	std::vector<guide::PromptBlock> blocks_;
};

/// Adds the block of each placeholder of a finding (`guide::FINDING_PLACEHOLDERS`, but the cut notice) to `writer`, from
/// `evidence` (whose finding is set) and its `guidance` (null for none).
void add_finding_blocks(
		BlockWriter &writer, const GubbinsEvidence &evidence, const godot::Ref<GubbinsGuidance> &guidance);

} // namespace gubbins
