#include "modules/remote/code_place.h"

#include <algorithm>
#include <mutex>
#include <utility>

#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/classes/script_backtrace.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/shader_include.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/log_listener.h"
#include "core/logic/script_parts.h"
#include "core/text.h"

namespace gubbins::remote {

namespace {

/// The most errors that an answer names.
constexpr std::size_t MOST_ERRORS = 10;

/// Keeps the errors of code while it loads. A shader tells none to the caller, and a script only a number.
class CodeErrors : public LogReader {
public:
	/// The one, because a reader must live until the library unloads.
	static CodeErrors &shared() {
		static CodeErrors errors;
		return errors;
	}

	/// The errors while `load` runs, a line each.
	template <typename Load>
	std::string during(Load &&load) {
		{
			const std::lock_guard lock(mutex_);
			lines_.clear();
		}
		LogListener::add(*this);
		load();
		LogListener::remove(*this);
		const std::lock_guard lock(mutex_);
		std::string text;
		for (const std::string &line : lines_) {
			text += "\n  " + line;
		}
		return text;
	}

	void on_message(const godot::String & /*message*/, bool /*error*/) override {}
	void on_error(const LogError &error) override {
		const logic::LogKind kind = log_kind_of(error.type);
		// A script that runs as it loads, for a static variable, can have an error too. It has a stack.
		if (kind != logic::LogKind::SHADER_ERROR && (kind != logic::LogKind::SCRIPT_ERROR || !error.traces.is_empty())) {
			return;
		}
		const std::lock_guard lock(mutex_);
		if (lines_.size() < MOST_ERRORS) {
			lines_.push_back(utf8_of(error.file) + ":" + std::to_string(error.line) + ": " + utf8_of(error.rationale.is_empty() ? error.code : error.rationale));
		}
	}

private:
	std::mutex mutex_;
	std::vector<std::string> lines_;
};

/// Gives `resource` the code `code`. Answers false where a script does not load with it.
bool load_code(const godot::Ref<godot::Resource> &resource, const godot::String &code) {
	if (auto *script = godot::Object::cast_to<godot::Script>(resource.ptr())) {
		script->set_source_code(code);
		return script->reload(true) == godot::OK;
	}
	if (auto *shader = godot::Object::cast_to<godot::Shader>(resource.ptr())) {
		shader->set_code(code);
		// Waits for the renderer, which can compile on a thread of its own, so that its errors are there.
		shader->get_shader_uniform_list();
	} else if (auto *include = godot::Object::cast_to<godot::ShaderInclude>(resource.ptr())) {
		include->set_code(code);
	}
	return true;
}

/// Whether a function of a script is under way on this thread. Godot frees it with the old code.
bool is_script_under_way() {
	const godot::TypedArray<godot::Ref<godot::ScriptBacktrace>> traces = godot::Engine::get_singleton()->capture_script_backtraces(false);
	for (std::int64_t index = 0; index < traces.size(); ++index) {
		if (const godot::Ref<godot::ScriptBacktrace> trace = traces[index]; trace.is_valid() && trace->get_frame_count() > 0) {
			return true;
		}
	}
	return false;
}

class CodePlace : public VariantPlace {
public:
	explicit CodePlace(const std::vector<LoadedCode> &files) {
		name_ = "The code of ";
		for (const LoadedCode &file : files) {
			name_ += (resources_.empty() ? "" : ", ") + utf8_of(file.resource->get_path());
			resources_.push_back(file.resource);
		}
	}

	std::string name() const override { return name_; }
	std::string problem() const override { return problem_; }

	std::optional<godot::Variant> read() const override {
		godot::PackedStringArray codes;
		for (const godot::Ref<godot::Resource> &resource : resources_) {
			codes.push_back(code_of(resource));
		}
		return codes;
	}

	void write(const godot::Variant &value) override {
		const godot::PackedStringArray codes = value;
		problem_.clear();
		if (is_script_under_way()) {
			problem_ = name_ + " cannot change while a script of the game runs.";
			return;
		}
		std::vector<LoadedCode> files;
		for (std::size_t index = 0; index < resources_.size(); ++index) {
			files.push_back({ resources_[index], codes[static_cast<std::int64_t>(index)] });
		}
		// A script that fails has no function until other code loads, so none is touched before all of them passed.
		if (const std::string errors = script_errors(files); !errors.empty()) {
			problem_ = name_ + " did not change, because this code does not load:" + errors;
			return;
		}
		const godot::PackedStringArray before = *read();
		const std::string errors = load_all(codes);
		if (errors.empty()) {
			return;
		}
		problem_ = name_ + " did not change, because this code does not load:" + errors;
		if (const std::string again = load_all(before); !again.empty()) {
			problem_ += "\nThe code before it does not load any more either, so start the game again:" + again;
		}
	}

private:
	/// Loads all of `codes` and answers the errors, or empty.
	std::string load_all(const godot::PackedStringArray &codes) {
		bool is_good = true;
		const auto load = [&] {
			for (std::size_t index = 0; index < resources_.size(); ++index) {
				is_good = load_code(resources_[index], codes[static_cast<std::int64_t>(index)]) && is_good;
			}
		};
		std::string errors = CodeErrors::shared().during(load);
		const bool has_shader = std::any_of(resources_.begin(), resources_.end(), [](const auto &one) { return godot::Object::cast_to<godot::Script>(one.ptr()) == nullptr; });
		if (is_good && has_shader && resources_.size() > 1 && !errors.empty()) {
			// A shader compiles as its include changes, before its own code is there. Only the errors that stay are true.
			errors = CodeErrors::shared().during(load);
		}
		return is_good || !errors.empty() ? errors : "\n  Godot gave no reason.";
	}

	std::vector<godot::Ref<godot::Resource>> resources_;
	std::string name_;
	std::string problem_;
};

} // namespace

godot::String code_of(const godot::Ref<godot::Resource> &resource) {
	if (const auto *script = godot::Object::cast_to<godot::Script>(resource.ptr())) {
		return script->get_source_code();
	}
	if (const auto *shader = godot::Object::cast_to<godot::Shader>(resource.ptr())) {
		return shader->get_code();
	}
	const auto *include = godot::Object::cast_to<godot::ShaderInclude>(resource.ptr());
	return include == nullptr ? godot::String() : include->get_code();
}

std::string script_errors(const std::vector<LoadedCode> &files) {
	bool is_good = true;
	std::string errors = CodeErrors::shared().during([&] {
		for (const LoadedCode &file : files) {
			if (godot::Object::cast_to<godot::Script>(file.resource.ptr()) == nullptr) {
				continue;
			}
			const godot::Ref<godot::Script> copy = godot::ClassDBSingleton::get_singleton()->instantiate("GDScript");
			// With the path of the real one, `class_name` and the use of its own class as a type are right in the copy.
			copy->set_path_cache(file.resource->get_path());
			// Else the engine would keep the copy for the static variables, in the place of the real one. On the first line, so that
			// the lines of the errors stay.
			const bool is_let_go = logic::names_word(utf8_of(file.wanted), "static_unload");
			copy->set_source_code((is_let_go ? godot::String() : godot::String("@static_unload ")) + file.wanted);
			is_good = copy->reload() == godot::OK && is_good;
		}
	});
	if (is_good) {
		return {};
	}
	return errors.empty() ? "\n  Godot gave no reason." : errors;
}

std::unique_ptr<VariantPlace> code_place(const std::vector<LoadedCode> &files) {
	return std::make_unique<CodePlace>(files);
}

} // namespace gubbins::remote
