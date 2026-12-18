#pragma once

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/logic/redactor.h"

namespace gubbins {

/// Takes what is personal out of a text before anyone sees it (`logic::Redactor` holds its rules): it rewrites
/// absolute paths to `res://` or `user://` (or `<outside project>`), and removes the operating system's user name, the
/// machine's and host's names, email addresses, IP addresses and token-like strings. Each prompt and evidence bundle
/// the suite builds passes one on its whole text.
///
/// `for_this_game()` is told the project's and the user data folder, the user names and the host names from the
/// engine, the operating system and the environment (never a serial or a device id); a test sets them itself. Its rules are prepared once,
/// when an input changes, and reused for every text.
class GubbinsRedactor : public godot::RefCounted {
	GDCLASS(GubbinsRedactor, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// A redactor told of the machine the game runs on: the project's folder, the user data folder, the user names
	/// (`USERNAME`, `USER`, `LOGNAME` and the home folder's name) and the host names (the system's own,
	/// `machine_host_names`, then `COMPUTERNAME`, `HOSTNAME` and `HOST`).
	static godot::Ref<GubbinsRedactor> for_this_game();

	void set_project_path(const godot::String &path);
	godot::String get_project_path() const { return project_path_; }
	void set_user_path(const godot::String &path);
	godot::String get_user_path() const { return user_path_; }
	void set_user_names(const godot::PackedStringArray &names);
	godot::PackedStringArray get_user_names() const { return user_names_; }
	void set_host_names(const godot::PackedStringArray &names);
	godot::PackedStringArray get_host_names() const { return host_names_; }

	/// `text` redacted. Its counts are `get_counts` until the next call.
	godot::String redact(const godot::String &text);
	/// What the last `redact` did: every kind's name (`logic::redaction_kind_name`) to its count, 0 included.
	godot::Dictionary get_counts() const { return counts_; }

	/// The prepared rules, for native code (an evidence bundle's worker takes a copy).
	const logic::Redactor &rules();
	/// `counts` as `get_counts` gives them.
	static godot::Dictionary counts_of(const logic::RedactionCounts &counts);

private:
	godot::String project_path_;
	godot::String user_path_;
	godot::PackedStringArray user_names_;
	godot::PackedStringArray host_names_;
	logic::Redactor rules_;
	bool prepared_ = false;
	godot::Dictionary counts_;
};

} // namespace gubbins
