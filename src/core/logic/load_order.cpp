#include "core/logic/load_order.h"

#include <functional>

namespace gubbins::logic {

std::vector<std::string> load_order(const ScriptBases &bases, const std::set<std::string> &changed) {
	std::vector<std::string> order;
	// By script that was looked at: whether it is one of them. An inner class can extend a script that extends its own, so
	// each is noted before its bases are.
	std::map<std::string, bool> known;
	const std::function<bool(const std::string &)> look_at = [&](const std::string &script) {
		if (const auto found = known.find(script); found != known.end()) {
			return found->second;
		}
		known[script] = changed.contains(script);
		bool follows = false;
		if (const auto own = bases.find(script); own != bases.end()) {
			for (const std::string &base : own->second) {
				follows = look_at(base) || follows;
			}
		}
		if (follows || changed.contains(script)) {
			known[script] = true;
			order.push_back(script);
		}
		return known[script];
	};
	for (const std::string &script : changed) {
		look_at(script);
	}
	for (const auto &[script, own] : bases) {
		look_at(script);
	}
	return order;
}

} // namespace gubbins::logic
