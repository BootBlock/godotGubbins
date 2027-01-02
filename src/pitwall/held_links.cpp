#include "pitwall/held_links.h"

#include <utility>

namespace gubbins::pitwall {

std::shared_ptr<HeldLinks::Held> HeldLinks::hold(const remote::Session &session, GameReply &problem, const Interest *interest) {
	if (std::shared_ptr<Held> held = find(session.id)) {
		return held;
	}
	// A game can take seconds to greet, and the calls for other games do not wait for it.
	std::unique_ptr<GameLink> link = GameLink::open(session, client_, {}, problem, {}, 0, interest);
	if (link == nullptr) {
		return nullptr;
	}
	const std::lock_guard lock(mutex_);
	std::erase_if(links_, [](const auto &one) { return !remote::still_runs(one.second->session); });
	std::shared_ptr<Held> &place = links_[session.id];
	if (place == nullptr) {
		place.reset(new Held{ session, std::move(link), {} });
	}
	return place;
}

std::shared_ptr<HeldLinks::Held> HeldLinks::find(const std::string &id) const {
	const std::lock_guard lock(mutex_);
	const auto found = links_.find(id);
	return found == links_.end() ? nullptr : found->second;
}

std::vector<std::shared_ptr<HeldLinks::Held>> HeldLinks::running() {
	const std::lock_guard lock(mutex_);
	std::erase_if(links_, [](const auto &one) { return !remote::still_runs(one.second->session); });
	std::vector<std::shared_ptr<Held>> links;
	for (const auto &[_, held] : links_) {
		links.push_back(held);
	}
	return links;
}

} // namespace gubbins::pitwall
