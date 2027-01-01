#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

#include "pitwall/reply.h"

namespace gubbins::pitwall {

/// A text that teaches an agent one task.
struct Guide {
	std::string_view topic;
	/// The file as it is in the skill's folder, or docs/pitwall.md.
	std::string_view text;
};

inline constexpr std::size_t GUIDE_COUNT = 20;
/// Every guide, the skill itself first and the reference last.
extern const std::array<Guide, GUIDE_COUNT> GUIDES;

/// The guide `topic` for an agent, or empty where none has that name. The header of the skill is for its client only, so it
/// is left out.
std::string_view guide_text(std::string_view topic);

/// What the tool `guide` answers: the guide `topic`, or its one section with the heading `section`, where case and backticks do
/// not count. Of a guide that is longer than one answer it gives only the start, which has the list of its sections.
ToolAnswer guide_answer(std::string_view topic, std::string_view section);

/// A place in the guides. `section` is empty for a whole guide.
struct HelpPlace {
	std::string_view topic;
	std::string_view section;
};
/// The place that helps after the error `code` of `tool`. `view` is that of `inspect`.
HelpPlace help_after(std::string_view code, std::string_view tool, std::string_view view);

/// `answer`, and where it is an error also the place in the guides that helps.
ToolAnswer with_topic(ToolAnswer answer, std::string_view tool, std::string_view view);

} // namespace gubbins::pitwall
