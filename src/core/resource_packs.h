#pragma once

#include <string>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>

namespace gubbins {

/// What went wrong reading a pack: the folder or file at fault and why.
struct PackProblem {
	godot::String path;
	std::string reason;
};

/// The resources a list of packs holds, in their order, with what went wrong reading them.
struct PackContents {
	std::vector<godot::Ref<godot::Resource>> resources;
	std::vector<PackProblem> problems;
};

/// Every `class_name` resource of `packs`, in order: each pack a folder of resources (`.tres` or `.res`), read in the
/// order of their file names from the loader's own listing (which an exported game's remapped and converted resources
/// keep). A file that is not a `class_name` is reported; a pack folder that does not exist is reported, except
/// `shipped_pack`'s (a build may ship without it). The suite's packs of data (rules, guidance) all load through it.
PackContents collect_pack(const godot::PackedStringArray &packs, const godot::String &shipped_pack,
		const godot::StringName &class_name);

/// Loads the files of packs on the engine's worker threads, and keeps them until `clear`, so that a `collect_pack` of them
/// finds each in the engine's cache and the main thread reads no file. The main thread's.
class PacksAhead {
public:
	PacksAhead() = default;
	~PacksAhead() { clear(); }
	PacksAhead(const PacksAhead &) = delete;
	PacksAhead &operator=(const PacksAhead &) = delete;

	/// Begins to load the files of `packs` too. A file that is loaded already costs one look at the cache.
	void add(const godot::PackedStringArray &packs);
	/// Whether every file is read. One with a fault counts as read: `collect_pack` reports it.
	bool is_ready();
	/// Lets go of the files. It waits for those that are not read yet.
	void clear();

private:
	std::vector<godot::String> waiting_;
	std::vector<godot::Ref<godot::Resource>> loaded_;
};

/// The packs a project loads of one kind: `shipped_pack`, then the folders of the Project Setting `setting`, in order.
godot::PackedStringArray configured_packs(const godot::String &shipped_pack, const godot::String &setting);

/// Declares `setting`, a list of pack folders, in the Project Settings.
void declare_packs_setting(const godot::String &setting);

} // namespace gubbins
