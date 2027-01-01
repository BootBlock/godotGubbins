#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

namespace gubbins::logic {

/// By script: the scripts whose classes its own classes extend.
using ScriptBases = std::map<std::string, std::set<std::string>>;

/// `changed` and every script of `bases` that extends one of them, also through others, each after those that it extends.
std::vector<std::string> load_order(const ScriptBases &bases, const std::set<std::string> &changed);

} // namespace gubbins::logic
