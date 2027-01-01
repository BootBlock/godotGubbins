#include "core/logic/load_order.h"

#include <functional>

namespace gubbins::logic {

namespace {

/// The scripts of `changed`, and each that extends one of them, however far away. Inner classes can make a circle of files.
std::set<std::string> with_followers(const ScriptBases &bases, const std::set<std::string> &changed) {
	std::map<std::string, std::vector<std::string>> extended_by;
	for (const auto &[script, own] : bases) {
		for (const std::string &base : own) {
			extended_by[base].push_back(script);
		}
	}
	std::set<std::string> all = changed;
	std::vector<std::string> open(changed.begin(), changed.end());
	while (!open.empty()) {
		const auto followers = extended_by.find(open.back());
		open.pop_back();
		if (followers == extended_by.end()) {
			continue;
		}
		for (const std::string &script : followers->second) {
			if (all.insert(script).second) {
				open.push_back(script);
			}
		}
	}
	return all;
}

} // namespace

std::vector<std::string> load_order(const ScriptBases &bases, const std::set<std::string> &changed) {
	const std::set<std::string> wanted = with_followers(bases, changed);
	std::vector<std::string> order;
	std::set<std::string> seen;
	// Each is noted before its bases are, because of the circles.
	const std::function<void(const std::string &)> add = [&](const std::string &script) {
		if (!wanted.contains(script) || !seen.insert(script).second) {
			return;
		}
		if (const auto own = bases.find(script); own != bases.end()) {
			for (const std::string &base : own->second) {
				add(base);
			}
		}
		order.push_back(script);
	};
	// The changed ones first: in a circle, what follows them must not come before them.
	for (const std::set<std::string> *scripts : { &changed, &wanted }) {
		for (const std::string &script : *scripts) {
			add(script);
		}
	}
	return order;
}

} // namespace gubbins::logic
