#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "modules/advisor/logic/static_read.h"

namespace gubbins {

/// The mark of a script's text, to tell whether two texts are the same.
inline std::size_t source_mark(const std::string &source) {
	return std::hash<std::string>{}(source);
}

/// One cost scope in a script of the project: the script's path, the mark of its file's text (`source_mark`), that
/// text's reading, and the scope's place in it.
struct ScopePlace {
	std::string script_path;
	std::size_t source = 0;
	std::shared_ptr<const advisor::StaticRead> read;
	std::size_t scope = 0;

	const advisor::ScopeSite &site() const { return read->scopes()[scope]; }
};

/// Where the project's scripts begin their cost scopes, by name: every `.gd` file under `res://`, but not those of
/// `res://addons`, of a hidden folder or of one with a `.gdignore`. Nothing is read until the first `refresh`; from
/// then on a refresh reads again only the files whose modified time moved.
///
/// The files are read as text on the engine's `WorkerThreadPool`, which touches no resource and no node. The task works
/// on data of its own; the main thread takes the result (`collect`), so the two never share anything but the word to
/// stop. The index waits for its task as it is let go.
class ScopeSiteIndex {
public:
	ScopeSiteIndex() = default;
	~ScopeSiteIndex();
	ScopeSiteIndex(const ScopeSiteIndex &) = delete;
	ScopeSiteIndex &operator=(const ScopeSiteIndex &) = delete;

	/// Starts bringing the index up to date, unless it is on its way.
	void refresh();
	/// Whether a refresh is under way, or done and not yet collected.
	bool is_refreshing() const { return job_ != nullptr; }
	/// Takes the result of a refresh that is done: true where none is under way any more.
	bool collect();
	/// Stops a refresh, and forgets what it found.
	void cancel();

	/// Every name a script gives a scope as a literal or a constant, each once, in order.
	std::vector<std::string> names() const;
	/// Every place that begins a scope of that name, in the order of their paths and lines.
	std::vector<ScopePlace> places_of(std::string_view name) const;
	/// Whether the project's scripts are compiled, with no source to read, as in an exported game.
	bool lacks_source() const { return lacks_source_; }

private:
	/// A script file as it was last read: its scopes' reading, or null where it begins none.
	struct ScriptFile {
		std::uint64_t modified = 0;
		std::size_t source = 0;
		std::shared_ptr<const advisor::StaticRead> read;
	};
	using ScriptFiles = std::map<std::string, ScriptFile>;

	/// One refresh, the task's own.
	struct Job {
		/// The files as they were, then as they are.
		ScriptFiles files;
		bool lacks_source = false;
		std::atomic<bool> cancelled{ false };
		std::int64_t task = -1;
	};

	static void run(void *job);
	static void walk(Job &job);

	ScriptFiles files_;
	bool lacks_source_ = false;
	std::unique_ptr<Job> job_;
};

} // namespace gubbins
