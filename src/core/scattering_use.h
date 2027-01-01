#pragma once

#include <cstdint>
#include <unordered_map>

#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gubbins {

/// Finds which nodes are drawn with a material that scatters light below its surface. It reads each material, mesh and
/// shader once.
class ScatteringUse {
public:
	bool is_used_by(const godot::Node &node);
	void clear();

private:
	bool is_used_by(const godot::Ref<godot::Material> &material);
	bool is_used_by(const godot::Ref<godot::Mesh> &mesh);
	bool is_used_by(const godot::Ref<godot::Shader> &shader);
	/// Whether `code` of the file `path`, or a file that it includes, writes the strength of the scattering.
	bool is_written_in(const godot::String &code, const godot::String &path);

	/// By the id of a resource that was read already.
	std::unordered_map<std::uint64_t, bool> seen_;
};

} // namespace gubbins
