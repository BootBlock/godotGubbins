#include "modules/remote/remote_link.h"

#include <utility>
#include <vector>

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/resource_uid.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include "core/agent_link.h"
#include "core/gubbins_info.h"
#include "core/gubbins_redactor.h"
#include "core/machine_names.h"
#include "core/project_setting.h"
#include "core/running_tree.h"
#include "core/text.h"
#include "modules/remote/experiment.h"
#include "modules/remote/experiment_calls.h"
#include "modules/remote/figures_calls.h"
#include "modules/remote/findings_calls.h"
#include "modules/remote/fixed_time.h"
#include "modules/remote/game_start.h"
#include "modules/remote/input_call.h"
#include "modules/remote/inspect_calls.h"
#include "modules/remote/live_watches.h"
#include "modules/remote/log_keeper.h"
#include "modules/remote/logic/kept_runs.h"
#include "modules/remote/logic/token.h"
#include "modules/remote/platform/system.h"
#include "modules/remote/picture_call.h"
#include "modules/remote/remote_calls.h"
#include "modules/remote/scripts_call.h"
#include "modules/remote/time_control.h"
#include "modules/remote/waits_call.h"
#include "modules/remote/watch_calls.h"

namespace gubbins::remote {

namespace {

/// How many random texts are drawn for an id that no other session has.
constexpr int MOST_DRAWS = 64;
/// The value of the environment variable for a link of a game that belongs to no program.
constexpr const char *ALONE = "1";

void forget_client(const godot::String &client) {
	LiveWatches::shared().forget(utf8_of(client));
	Experiment::shared().forget(utf8_of(client));
}

/// Ends the game as its own quit does.
void quit_game() {
	if (godot::SceneTree *tree = running_tree()) {
		tree->quit();
	}
}

/// The value after the engine's argument `name` or `other_name`, or empty.
godot::String argument_after(const godot::PackedStringArray &arguments, const char *name, const char *other_name) {
	for (int64_t index = 0; index + 1 < arguments.size(); ++index) {
		if (arguments[index] == name || arguments[index] == other_name) {
			return arguments[index + 1];
		}
	}
	return {};
}

/// What the game starts with, as a path of the project where that is known: the script or the scene of the command line,
/// or the main scene.
godot::String start_of(const godot::PackedStringArray &arguments) {
	godot::String start = argument_after(arguments, "-s", "--script");
	for (int64_t index = 0; index < arguments.size() && start.is_empty(); ++index) {
		const godot::String &argument = arguments[index];
		if (argument.ends_with(".tscn") || argument.ends_with(".scn") || argument.begins_with("uid://")) {
			start = argument;
		}
	}
	if (start.is_empty()) {
		start = read_setting<godot::String>("application/run/main_scene", godot::String());
	}
	if (start.begins_with("uid://")) {
		const godot::ResourceUID *ids = godot::ResourceUID::get_singleton();
		const int64_t id = ids->text_to_id(start);
		start = ids->has_id(id) ? ids->get_id_path(id) : godot::String();
	}
	return start;
}

/// The file that the engine writes its log to, or empty.
godot::String log_file_of() {
	const godot::ProjectSettings *settings = godot::ProjectSettings::get_singleton();
	// The engine takes this argument out of the command line that it gives a script.
	const std::string argument = log_file_argument(command_line());
	if (!argument.empty()) {
		const godot::String given = settings->globalize_path(string_of(argument));
		// The engine opened a relative path from the folder that it works in, also in an exported game.
		return given.is_relative_path() ? godot::DirAccess::open(".")->get_current_dir().path_join(given) : given;
	}
	if (!static_cast<bool>(settings->get_setting_with_override("debug/file_logging/enable_file_logging"))) {
		return {};
	}
	return settings->globalize_path(settings->get_setting_with_override("debug/file_logging/log_path"));
}

std::int64_t now_s() {
	return static_cast<std::int64_t>(godot::Time::get_singleton()->get_unix_time_from_system());
}

} // namespace

std::unique_ptr<RemoteLink> RemoteLink::running_;

bool RemoteLink::starts_behind() {
	// The engine has no object for this yet.
	return !environment_value(BEHIND_ENVIRONMENT).empty();
}

void RemoteLink::stay_behind() {
	// Of the engine's objects, only this one is there at the core level.
	godot::ProjectSettings *settings = godot::ProjectSettings::get_singleton();
	settings->set_setting("display/window/size/mode", static_cast<std::int64_t>(godot::DisplayServer::WINDOW_MODE_MINIMIZED));
	settings->set_setting("display/window/size/no_focus", true);
}

void RemoteLink::open_if_asked() {
	godot::OS *os = godot::OS::get_singleton();
	const std::string asked = utf8_of(os->get_environment(ENVIRONMENT));
	if (asked != ALONE && !is_token(asked)) {
		return;
	}
	// A program that the game starts must not open a link of its own, and has windows of its own.
	os->unset_environment(ENVIRONMENT);
	os->unset_environment(BEHIND_ENVIRONMENT);
	GameStart::Wishes wishes{ os->has_environment(HELD_ENVIRONMENT), std::nullopt };
	if (const godot::String seed = os->get_environment(SEED_ENVIRONMENT); seed.is_valid_int()) {
		wishes.seed = seed.to_int();
	}
	os->unset_environment(HELD_ENVIRONMENT);
	os->unset_environment(SEED_ENVIRONMENT);
	if (running_ != nullptr || godot::Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	std::unique_ptr<RemoteLink> link(new RemoteLink);
	std::string problem;
	if (!link->open(asked, problem)) {
		ERR_PRINT("godotGubbins: the link for agents did not open. " + string_of(problem));
		return;
	}
	running_ = std::move(link);
	if (!running_->session_.starter.empty()) {
		// A person's own game stays as it is.
		GameStart::prepare(wishes);
	}
	AgentLink::set_open(true);
	godot::UtilityFunctions::print(
			"godotGubbins: a link for agents is open. The name of this game is " + string_of(running_->session_.id) + ".");
}

bool RemoteLink::open(const std::string &asked, std::string &problem) {
	const std::string folder = private_folder();
	sessions_ = private_subfolder(folder, "sessions");
	const std::string sockets = private_subfolder(folder, "links");
	const std::string runs = private_subfolder(folder, "runs");
	TokenBytes bytes{};
	if (sessions_.empty() || sockets.empty()) {
		problem = "Pitwall found no private folder for this user account.";
		return false;
	}
	tidy_sessions(sessions_, sockets, now_s());
	tidy_runs(runs);

	const godot::PackedStringArray arguments = godot::OS::get_singleton()->get_cmdline_args();
	const godot::ProjectSettings *settings = godot::ProjectSettings::get_singleton();
	const godot::String start = start_of(arguments);
	// A script can be anywhere on the machine, and every client reads this.
	const logic::Redactor redactor = GubbinsRedactor::for_this_game()->rules();
	session_.scene = redactor.redact(utf8_of(start)).text;
	session_.name = utf8_of(read_setting<godot::String>("application/config/name", godot::String()));
	if (godot::OS::get_singleton()->has_feature("editor")) {
		session_.project = utf8_of(settings->globalize_path("res://"));
	}
	session_.version = utf8_of(GubbinsInfo::get_version());
	session_.log_file = utf8_of(log_file_of());
	session_.user_folder = utf8_of(godot::OS::get_singleton()->get_user_data_dir());
	session_.starter = asked == ALONE ? std::string() : asked;
	session_.process_id = own_process_id();
	session_.process_start = process_start(session_.process_id).value_or(0);
	session_.opened = now_s();

	const std::string stem = redactor.redact(start.is_empty() ? session_.name : utf8_of(start.get_file().get_basename())).text;
	std::string random;
	for (int draw = 0; draw < MOST_DRAWS && (session_.id.empty() || has_session(sessions_, session_.id)); ++draw) {
		if (!random_bytes(bytes)) {
			problem = "The system gave no random numbers.";
			return false;
		}
		random = token_text(bytes);
		session_.id = remote::session_id(stem, random);
	}
	// The rest of the text is not in the id, so the id tells nobody the address.
	session_.address = socket_address(sockets, session_.id, std::string_view(random).substr(32, 16));
	if (!random_bytes(bytes)) {
		problem = "The system gave no random numbers.";
		return false;
	}
	session_.token = token_text(bytes);

	Desk::Options options;
	options.socket = LocalSocket::listen(session_.address, problem);
	if (options.socket == nullptr) {
		return false;
	}
	LogKeeper &log = LogKeeper::shared();
	options.token = session_.token;
	options.greeting.text = "This is the game " + session_.id + ".";
	options.greeting.fields = { { "game", session_.id }, { "version", session_.version } };
	options.calls = base_calls(log.ring());
	add_inspect_calls(options.calls);
	add_watch_calls(options.calls);
	add_input_calls(options.calls);
	add_findings_calls(options.calls);
	add_figures_calls(options.calls, log.ring());
	add_experiment_calls(options.calls);
	options.calls.push_back(waits_call());
	options.calls.push_back(scripts_call());
	options.calls.push_back(picture_call());
	options.redactor = redactor;
	options.starter = session_.starter;
	options.ask_end = [] { callable_mp_static(&quit_game).call_deferred(); };
	options.force_end = &end_own_process;
	options.on_client_gone = [](const std::string &client) { callable_mp_static(&forget_client).call_deferred(string_of(client)); };
	options.ask_main = [] {
		callable_mp_static(&RemoteLink::serve).call_deferred();
		FixedTime::wake();
	};
	if (!write_session(sessions_, session_)) {
		problem = "The file of the session could not be written.";
		return false;
	}
	log.start([redactor](std::string_view text, std::size_t unsure_bytes) { return redactor.redact(text, unsure_bytes); });
	log.tell(&LiveWatches::shared().log());
	AgentLink::add_holder(&Experiment::shared());
	AgentLink::add_holder(&LiveWatches::shared());
	keep_records(runs, session_.id);
	desk_ = std::make_unique<Desk>(std::move(options));
	return true;
}

RemoteLink::~RemoteLink() {
	if (desk_ != nullptr) {
		desk_.reset();
		clear_watch();
		AgentLink::remove_holder(&LiveWatches::shared());
		AgentLink::remove_holder(&Experiment::shared());
		Experiment::shared().end("The link of the game closed.");
		session_.verdicts = LiveWatches::shared().end_runs();
		LiveWatches::shared().clear();
		FixedTime::end();
		TimeControl::clear();
		LogKeeper::shared().stop();
		LogKeeper::shared().tell(nullptr);
		end_session(sessions_, std::move(session_), now_s());
	}
}

void RemoteLink::close() {
	GameStart::close();
	running_.reset();
	AgentLink::set_open(false);
}

void RemoteLink::serve() {
	if (running_ == nullptr) {
		return;
	}
	LogKeeper::shared().main_goes_on();
	FixedTime::begin();
	const bool is_left = running_->desk_->serve();
	FixedTime::set_busy(is_left);
	if (!is_left) {
		return;
	}
	const godot::Callable again = callable_mp_static(&RemoteLink::serve);
	if (godot::SceneTree *tree = running_tree()) {
		if (!tree->is_connected("process_frame", again)) {
			tree->connect("process_frame", again, godot::Object::CONNECT_ONE_SHOT);
		}
		return;
	}
	// A main loop of the game's own has no frame to wait for, and a deferred call would run again at once.
	while (running_->desk_->serve()) {
	}
}

} // namespace gubbins::remote
