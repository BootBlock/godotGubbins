#include "core/scattering_use.h"

#include <godot_cpp/classes/base_material3d.hpp>
#include <godot_cpp/classes/cpu_particles3d.hpp>
#include <godot_cpp/classes/csg_mesh3d.hpp>
#include <godot_cpp/classes/csg_shape3d.hpp>
#include <godot_cpp/classes/geometry_instance3d.hpp>
#include <godot_cpp/classes/gpu_particles3d.hpp>
#include <godot_cpp/classes/grid_map.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/mesh_library.hpp>
#include <godot_cpp/classes/multi_mesh.hpp>
#include <godot_cpp/classes/multi_mesh_instance3d.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/shader_include.hpp>
#include <godot_cpp/classes/shader_material.hpp>

namespace gubbins {

namespace {

const char *const STRENGTH = "SSS_STRENGTH";
const char *const INCLUDE = "#include";

} // namespace

void ScatteringUse::clear() {
	seen_.clear();
}

bool ScatteringUse::is_used_by(const godot::Node &node) {
	if (const auto *map = godot::Object::cast_to<godot::GridMap>(&node)) {
		const godot::Ref<godot::MeshLibrary> library = map->get_mesh_library();
		if (library.is_null()) {
			return false;
		}
		for (const std::int32_t item : library->get_item_list()) {
			if (is_used_by(library->get_item_mesh(item))) {
				return true;
			}
		}
		return false;
	}
	const auto *geometry = godot::Object::cast_to<godot::GeometryInstance3D>(&node);
	if (geometry == nullptr) {
		return false;
	}
	if (is_used_by(geometry->get_material_overlay())) {
		return true;
	}
	if (const godot::Ref<godot::Material> material = geometry->get_material_override(); material.is_valid()) {
		return is_used_by(material);
	}
	if (const auto *instance = godot::Object::cast_to<godot::MeshInstance3D>(geometry)) {
		const godot::Ref<godot::Mesh> mesh = instance->get_mesh();
		for (std::int32_t surface = 0; mesh.is_valid() && surface < mesh->get_surface_count(); ++surface) {
			if (is_used_by(instance->get_active_material(surface))) {
				return true;
			}
		}
	} else if (const auto *many = godot::Object::cast_to<godot::MultiMeshInstance3D>(geometry)) {
		const godot::Ref<godot::MultiMesh> multi = many->get_multimesh();
		return multi.is_valid() && is_used_by(multi->get_mesh());
	} else if (const auto *drops = godot::Object::cast_to<godot::CPUParticles3D>(geometry)) {
		return is_used_by(drops->get_mesh());
	} else if (const auto *sparks = godot::Object::cast_to<godot::GPUParticles3D>(geometry)) {
		for (std::int32_t pass = 0; pass < sparks->get_draw_passes(); ++pass) {
			if (is_used_by(sparks->get_draw_pass_mesh(pass))) {
				return true;
			}
		}
	} else if (godot::Object::cast_to<godot::CSGShape3D>(geometry) != nullptr) {
		// Each kind of solid has the property, and the one that combines others has none.
		const godot::Ref<godot::Material> material = geometry->get("material");
		auto *solid = const_cast<godot::CSGMesh3D *>(godot::Object::cast_to<godot::CSGMesh3D>(geometry));
		// Without a material of its own, a solid made from a mesh has those of the mesh.
		return material.is_null() && solid != nullptr ? is_used_by(solid->get_mesh()) : is_used_by(material);
	}
	return false;
}

bool ScatteringUse::is_used_by(const godot::Ref<godot::Mesh> &mesh) {
	if (mesh.is_null()) {
		return false;
	}
	const auto [found, is_new] = seen_.try_emplace(mesh->get_instance_id(), false);
	if (!is_new) {
		return found->second;
	}
	for (std::int32_t surface = 0; surface < mesh->get_surface_count(); ++surface) {
		if (is_used_by(mesh->surface_get_material(surface))) {
			return seen_[mesh->get_instance_id()] = true;
		}
	}
	return false;
}

bool ScatteringUse::is_used_by(const godot::Ref<godot::Material> &material) {
	if (material.is_null()) {
		return false;
	}
	const auto [found, is_new] = seen_.try_emplace(material->get_instance_id(), false);
	if (!is_new) {
		return found->second;
	}
	bool is_used = false;
	if (const auto *standard = godot::Object::cast_to<godot::BaseMaterial3D>(material.ptr())) {
		is_used = standard->get_feature(godot::BaseMaterial3D::FEATURE_SUBSURFACE_SCATTERING);
	} else if (const auto *own = godot::Object::cast_to<godot::ShaderMaterial>(material.ptr())) {
		is_used = is_used_by(own->get_shader());
	}
	return seen_[material->get_instance_id()] = is_used || is_used_by(material->get_next_pass());
}

bool ScatteringUse::is_used_by(const godot::Ref<godot::Shader> &shader) {
	if (shader.is_null()) {
		return false;
	}
	const bool is_new = seen_.try_emplace(shader->get_instance_id(), false).second;
	if (is_new) {
		seen_[shader->get_instance_id()] = is_written_in(shader->get_code(), shader->get_path());
	}
	return seen_[shader->get_instance_id()];
}

bool ScatteringUse::is_written_in(const godot::String &code, const godot::String &path) {
	if (code.contains(STRENGTH)) {
		return true;
	}
	for (std::int64_t at = code.find(INCLUDE); at >= 0; at = code.find(INCLUDE, at + 1)) {
		const godot::String named = code.substr(at).get_slice("\n", 0).get_slice("\"", 1);
		// As the engine reads it (ShaderPreprocessor::process_include): from the folder of the file that includes it.
		const godot::String included = named.is_relative_path() ? path.get_base_dir().path_join(named).simplify_path() : named;
		// The shader that is in use has loaded it, so this reads no file.
		if (!godot::ResourceLoader::get_singleton()->has_cached(included)) {
			continue;
		}
		const godot::Ref<godot::ShaderInclude> include = godot::ResourceLoader::get_singleton()->load(included);
		if (include.is_null()) {
			continue;
		}
		if (seen_.try_emplace(include->get_instance_id(), false).second) {
			seen_[include->get_instance_id()] = is_written_in(include->get_code(), include->get_path());
		}
		if (seen_[include->get_instance_id()]) {
			return true;
		}
	}
	return false;
}

} // namespace gubbins
