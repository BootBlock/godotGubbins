#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "modules/remote/notice_card.h"

namespace gubbins::remote {

/// The card in the game while an agent's change stays: what is changed, and when it goes back.
class ChangeNotice {
public:
	/// `lines` tells the changes, a line each. Their strings of the game are marked (`marked_string`).
	void show(std::vector<std::string> lines, std::int64_t left_s);
	/// Writes the card again where its time reads otherwise now.
	void tell(std::int64_t left_s);
	void hide();

private:
	std::vector<std::string> lines_;
	/// The time that it tells, and whether that is in minutes.
	std::optional<std::pair<std::int64_t, bool>> told_;
	NoticeCard card_;
};

} // namespace gubbins::remote
