#include "modules/remote/logic/reload_texts.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "core/logic/script_parts.h"

namespace gubbins::remote {

namespace {

/// The most places that a line names.
constexpr std::size_t MOST_NAMED = 8;

constexpr std::array<const char *, static_cast<std::size_t>(ReloadRisk::COUNT)> RISK_TEXTS{
	"A function that waits in an `await` stops for ever, and the undo does not bring it back. These can wait, now or in the new code (`session` `status` names the signals that something waits for)",
	"Godot frees the old code at once. Where a thread runs it at that moment, the game can crash. These scripts start threads",
	"A lambda that is connected to a signal can go silent for ever, because its function or value changes",
	"The values of these variables are lost or begin empty in objects that exist. New ones get no value of the code, and the undo does not bring lost ones back",
	"The old code does not load with the files as they are now. So the game keeps the new code until it starts again",
	"The editor's debugger is connected. An error in the code stops the game there until the user lets it go on",
};

std::string joined(const std::vector<std::string> &places) {
	std::string text;
	for (std::size_t index = 0; index < std::min(places.size(), MOST_NAMED); ++index) {
		text += (index == 0 ? "" : ", ") + places[index];
	}
	return places.size() > MOST_NAMED ? text + " and " + std::to_string(places.size() - MOST_NAMED) + " more" : text;
}

/// `first`, and then what only `second` has.
std::vector<std::string> united(std::vector<std::string> first, const std::vector<std::string> &second) {
	for (const std::string &one : second) {
		if (std::find(first.begin(), first.end(), one) == first.end()) {
			first.push_back(one);
		}
	}
	return first;
}

} // namespace

ReloadReading::ReloadReading(const std::vector<CodeFile> &files, bool keeps_static) {
	std::string changed;
	std::string followers;
	for (const CodeFile &file : files) {
		const auto placed = [&file](const std::string &name) { return file.path + ": " + name; };
		std::string &line = file.before == file.after ? followers : changed;
		line += (line.empty() ? "" : ", ") + file.path;
		if (!file.is_script) {
			continue;
		}
		const logic::ScriptLoss loss = logic::script_loss(file.before, file.after);
		if (loss.changes_base && problem_.empty()) {
			problem_ = file.path + " or a class in it extends something else now. The objects of a running game cannot follow that. Start the game again.";
		}
		// The undo loads the old code over the new one, which then loses its own waits and lambdas.
		const logic::ScriptLoss undo_loss = logic::script_loss(file.after, file.before);
		for (const std::string &name : united(logic::waiting_functions(file.before), logic::waiting_functions(file.after))) {
			add(ReloadRisk::AWAITS, placed(name));
		}
		for (const std::string &name : united(loss.lambdas, undo_loss.lambdas)) {
			add(ReloadRisk::LAMBDAS, placed(name));
		}
		for (const std::string &name : loss.new_variables) {
			add(ReloadRisk::VARIABLES, placed(name) + " (new)");
		}
		for (const std::string &name : loss.lost_variables) {
			add(ReloadRisk::VARIABLES, placed(name) + " (lost)");
		}
		for (const std::string &name : loss.lost_functions) {
			lost_functions_.push_back(placed(name));
		}
		if (logic::has_static_variable(file.before)) {
			runs_static_code_ = true;
			if (!keeps_static) {
				add(ReloadRisk::VARIABLES, placed("the static variables") + " (lost, because this game is an export)");
			}
		}
	}
	changes_line_ = "New code: " + changed + "." + (followers.empty() ? "" : " Loaded again, because they extend it: " + followers + ".");
}

void ReloadReading::add(ReloadRisk risk, std::string place) {
	places_[static_cast<std::size_t>(risk)].push_back(std::move(place));
}

std::string ReloadReading::refusal(const std::set<std::string> &accepted, bool measures) const {
	std::string text;
	std::string names;
	bool has_risk = false;
	for (std::size_t risk = 0; risk < places_.size(); ++risk) {
		if (places_[risk].empty()) {
			continue;
		}
		has_risk = true;
		if (!accepted.contains(RISK_NAMES[risk])) {
			text += std::string("\n- ") + RISK_NAMES[risk] + ": " + RISK_TEXTS[risk] + ": " + joined(places_[risk]) + ".";
			names += (names.empty() ? "\"" : ", \"") + std::string(RISK_NAMES[risk]) + "\"";
		}
	}
	const std::string not_measured = "With such a loss, only `\"measure\": false` is possible, because a measurement loads the code many times.";
	if (!text.empty()) {
		return "Nothing changed yet, because a reload would do more than change the code:" + text + "\nIf that is right for this game, give `\"accept\": [" + names + "]`. " +
				(measures ? not_measured + " " : "") + "Else start the game again, and it has the new files.";
	}
	return has_risk && measures ? not_measured : std::string();
}

std::vector<std::string> ReloadReading::notes() const {
	std::vector<std::string> notes;
	for (std::size_t risk = 0; risk < places_.size(); ++risk) {
		if (!places_[risk].empty()) {
			notes.push_back(std::string("Accepted, ") + RISK_NAMES[risk] + ": " + joined(places_[risk]) + ".");
		}
	}
	if (!lost_functions_.empty()) {
		notes.push_back("These functions are gone in the new code, so a signal that is connected to one calls nothing: " + joined(lost_functions_) + ".");
	}
	if (runs_static_code_) {
		notes.push_back("Each load runs the code that gives static variables their first values, though they keep those that they have.");
	}
	notes.push_back("`_ready` and `_init` did not run again. The files keep the new code, so the next start of the game has it.");
	return notes;
}

std::string no_code_reason(const std::string &path) {
	const auto ends_with = [&path](std::string_view end) { return std::string_view(path).ends_with(end); };
	if (!std::string_view(path).starts_with("res://") || path.find("::") != std::string::npos) {
		return path + " is no file of the project. Name it as `res://…`. Code that is stored in a scene cannot be loaded again by itself.";
	}
	if (ends_with(".gd") || ends_with(".gdshader") || ends_with(".gdshaderinc")) {
		return {};
	}
	if (ends_with(".glsl")) {
		return path + ": the game's own code made a pipeline of this compute shader and holds it, so a reload would change nothing. Start the game again.";
	}
	if (ends_with(".cs")) {
		return path + ": Godot cannot load C# again in a running game. Build it and start the game again.";
	}
	return path + " is no script or shader. `reload` takes .gd, .gdshader and .gdshaderinc. For a value or a resource, use `try`.";
}

} // namespace gubbins::remote
