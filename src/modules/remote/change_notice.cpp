#include "modules/remote/change_notice.h"

#include <algorithm>
#include <cstddef>

#include <godot_cpp/variant/string.hpp>

#include "core/gubbins_host.h"
#include "core/text.h"
#include "modules/remote/logic/node_text.h"

namespace gubbins::remote {

namespace {

/// The most changes that it names.
constexpr std::size_t MOST_NAMED = 3;
constexpr std::int64_t SECONDS_A_MINUTE = 60;

} // namespace

void ChangeNotice::show(std::vector<std::string> lines, std::int64_t left_s) {
	lines_ = std::move(lines);
	told_.reset();
	tell(left_s);
}

void ChangeNotice::tell(std::int64_t left_s) {
	// Minutes until the last one, so that the card is still beside the game.
	const bool is_minutes = left_s > SECONDS_A_MINUTE;
	const std::pair<std::int64_t, bool> next{ is_minutes ? (left_s + SECONDS_A_MINUTE - 1) / SECONDS_A_MINUTE : left_s, is_minutes };
	if (told_ == next) {
		card_.fit();
		return;
	}
	told_ = next;
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	NoticeCard::Text text;
	text.title = host->translate("Pitwall changed this game");
	for (std::size_t index = 0; index < std::min(lines_.size(), MOST_NAMED); ++index) {
		// The person at the game may read each string of it, so none is cleaned.
		text.lines.push_back(string_of(finish_strings(lines_[index], [](std::string &, std::size_t) {})));
	}
	if (lines_.size() > MOST_NAMED) {
		text.lines.push_back(host->translate_filled("More changes: {count}", { { "count", static_cast<std::int64_t>(lines_.size() - MOST_NAMED) } }));
	}
	text.note = is_minutes ? host->translate_filled("The game gets its own values back in less than {minutes} min.", { { "minutes", next.first } }) :
							 host->translate_filled("The game gets its own values back in {seconds} s.", { { "seconds", next.first } });
	card_.show(std::move(text));
}

void ChangeNotice::hide() {
	card_.hide();
	told_.reset();
	lines_.clear();
}

} // namespace gubbins::remote
