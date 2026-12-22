#pragma once

#include <vector>

#include <godot_cpp/variant/string.hpp>

namespace gubbins {

/// A baseline a prompt can name: its name, the scene it was taken in, and the `res://` path of its benchmark (empty
/// where the benchmark was not a resource of its own).
struct BaselineNote {
	godot::String name;
	godot::String scene;
	godot::String benchmark;
};

/// Reads the project's baselines from the disk.
using ReadBaselines = std::vector<BaselineNote> (*)();

/// Registers the reader of the baselines, which the benchmark module does while it runs (null as it unloads), so that a
/// prompt names them without depending on that module.
void set_baseline_reader(ReadBaselines reader);
/// The reader, or null where the benchmark module does not run.
ReadBaselines baseline_reader();

} // namespace gubbins
