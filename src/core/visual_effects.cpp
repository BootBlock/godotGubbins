#include "core/visual_effects.h"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/camera_attributes_physical.hpp>
#include <godot_cpp/classes/camera_attributes_practical.hpp>
#include <godot_cpp/classes/compositor.hpp>
#include <godot_cpp/classes/compositor_effect.hpp>
#include <godot_cpp/classes/cpu_particles3d.hpp>
#include <godot_cpp/classes/decal.hpp>
#include <godot_cpp/classes/directional_light3d.hpp>
#include <godot_cpp/classes/gpu_particles3d.hpp>
#include <godot_cpp/classes/grid_map.hpp>
#include <godot_cpp/classes/light3d.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/reflection_probe.hpp>
#include <godot_cpp/classes/rendering_device.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/classes/voxel_gi.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/classes/world_environment.hpp>

#include "core/main_environment.h"
#include "core/running_tree.h"
#include "core/text.h"

namespace gubbins {

namespace {

constexpr auto EFFECTS = static_cast<std::size_t>(VisualEffect::COUNT);

/// The last frames of the card's time come late, so that every effect needs some.
constexpr std::size_t SETTLE = 10;
/// For one that mixes each frame with those before it.
constexpr std::size_t SETTLE_HISTORY = 20;
/// Volumetric fog mixes more of them.
constexpr std::size_t SETTLE_FOG = 30;
/// SDFGI builds its cascades again.
constexpr std::size_t SETTLE_SDFGI = 40;

constexpr std::array<EffectFacts, EFFECTS> FACTS{ {
		{ "ssao", "Ambient occlusion (SSAO)", SETTLE },
		{ "ssil", "Indirect light (SSIL)", SETTLE_HISTORY },
		{ "ssr", "Screen-space reflections (SSR)", SETTLE },
		{ "sdfgi", "Global illumination (SDFGI)", SETTLE_SDFGI },
		{ "voxel_gi", "Global illumination (VoxelGI)", SETTLE_HISTORY },
		{ "glow", "Glow", SETTLE },
		{ "fog", "Fog", SETTLE },
		{ "volumetric_fog", "Volumetric fog", SETTLE_FOG },
		{ "depth_of_field", "Depth of field", SETTLE },
		{ "sun_shadows", "Shadows of the directional lights", SETTLE },
		{ "lamp_shadows", "Shadows of the other lights", SETTLE },
		{ "msaa", "MSAA", SETTLE },
		{ "taa", "TAA", SETTLE_HISTORY },
		{ "screen_aa", "FXAA or SMAA", SETTLE },
		{ "upscaling", "3D scale other than full size", SETTLE_HISTORY },
		{ "subsurface_scattering", "Subsurface scattering", SETTLE },
		{ "decals", "Decals", SETTLE },
		{ "reflection_probes", "Reflection probes", SETTLE },
		{ "particles", "3D particles", SETTLE },
		{ "compositor", "Compositor effect", SETTLE },
} };

const char *const ENVIRONMENT = "the view's environment:";
const char *const SCATTER_SETTING = "rendering/environment/subsurface_scattering/subsurface_scattering_quality";
/// What one step of the survey may cost: a node is 1, and one whose materials are read more.
constexpr std::int64_t NODES_A_STEP = 4'000;
constexpr std::int64_t MATERIAL_COST = 8;
/// A grid map has no property for its layers, and the renderer puts what has none into the first.
constexpr std::uint32_t GRID_MAP_LAYERS = 1;

/// A property of an object, which the change keeps alive where the engine counts who holds it.
class PropertyOfObject : public logic::ChangePlace<godot::Variant> {
public:
	PropertyOfObject(const EffectSwitch &at) :
			at_(at), held_(godot::Object::cast_to<godot::RefCounted>(godot::ObjectDB::get_instance(at.owner))) {}

	std::string name() const override { return at_.name; }
	std::optional<godot::Variant> read() const override {
		const godot::Object *owner = godot::ObjectDB::get_instance(at_.owner);
		return owner != nullptr ? std::optional(owner->get(at_.property)) : std::nullopt;
	}
	void write(const godot::Variant &value) override {
		// A handler of the value before this one can have freed it.
		if (godot::Object *owner = godot::ObjectDB::get_instance(at_.owner)) {
			owner->set(at_.property, value);
		}
	}

private:
	const EffectSwitch at_;
	const godot::Ref<godot::RefCounted> held_;
};

/// How well the renderer scatters light below surfaces. The engine tells nobody what it is, so it is taken to be what the
/// project's settings gave it.
class ScatterQuality : public logic::ChangePlace<godot::Variant> {
public:
	explicit ScatterQuality(std::string name) :
			name_(std::move(name)), last_(godot::ProjectSettings::get_singleton()->get_setting_with_override(SCATTER_SETTING)) {}

	std::string name() const override { return name_; }
	std::optional<godot::Variant> read() const override { return last_; }
	void write(const godot::Variant &value) override {
		last_ = value;
		godot::RenderingServer::get_singleton()->sub_surface_scattering_set_quality(static_cast<godot::RenderingServer::SubSurfaceScatteringQuality>(static_cast<std::int64_t>(value)));
	}
	bool is_readable() const override { return false; }

private:
	const std::string name_;
	godot::Variant last_;
};

std::string name_of(const godot::Node &node, const char *property) {
	return utf8_of(godot::String(node.get_path())) + ":" + property;
}

/// Whether `window` asks for an upscaler that mixes each frame with those before it, where the renderer has one. Godot runs
/// it at full size too.
bool asks_for_temporal(const godot::Window &window) {
	const godot::Viewport::Scaling3DMode mode = window.get_scaling_3d_mode();
	return (mode == godot::Viewport::SCALING_3D_MODE_FSR2 || mode == godot::Viewport::SCALING_3D_MODE_METALFX_TEMPORAL) &&
			godot::RenderingServer::get_singleton()->get_current_rendering_method() == "forward_plus";
}

/// Whether such an upscaler draws `window`. The engine takes another kind in its place for a picture above full size, and
/// on a device that has only the other kind of MetalFX (RendererViewport::_configure_3d_render_buffers).
bool upscales_in_time(const godot::Window &window) {
	if (!asks_for_temporal(window) || window.get_scaling_3d_scale() > 1.0) {
		return false;
	}
	const godot::RenderingDevice *device = godot::RenderingServer::get_singleton()->get_rendering_device();
	return window.get_scaling_3d_mode() == godot::Viewport::SCALING_3D_MODE_FSR2 || device == nullptr ||
			device->has_feature(godot::RenderingDevice::SUPPORTS_METALFX_TEMPORAL) || !device->has_feature(godot::RenderingDevice::SUPPORTS_METALFX_SPATIAL);
}

/// The compositor of a world. The engine has no call for it, but it takes that of the first node of this group
/// (WorldEnvironment::_update_current_compositor).
godot::Ref<godot::Compositor> compositor_of(const godot::SceneTree &tree, const godot::World3D &world) {
	const godot::String group = "_world_compositor_" + godot::String::num_uint64(world.get_scenario().get_id());
	const auto *first = godot::Object::cast_to<godot::WorldEnvironment>(const_cast<godot::SceneTree &>(tree).get_first_node_in_group(group));
	return first != nullptr ? first->get_compositor() : godot::Ref<godot::Compositor>();
}

/// The class that a person gave a compositor effect: its script's name, else its file's, else the engine's class.
std::string class_of(const godot::CompositorEffect &effect) {
	const godot::Ref<godot::Script> script = effect.get_script();
	if (script.is_null()) {
		return utf8_of(effect.get_class());
	}
	const godot::String global = script->get_global_name();
	return utf8_of(global.is_empty() ? script->get_path().get_file().get_basename() : global);
}

} // namespace

const EffectFacts &facts_of(VisualEffect effect) {
	return FACTS[static_cast<std::size_t>(effect)];
}

std::unique_ptr<logic::ChangePlace<godot::Variant>> place_of(const EffectSwitch &at) {
	if (at.owner.is_null()) {
		return std::make_unique<ScatterQuality>(at.name);
	}
	return std::make_unique<PropertyOfObject>(at);
}

void EffectSurvey::add(VisualEffect effect, godot::Object &owner, const char *property, const godot::Variant &off, std::string name) {
	at(effect).switches.push_back({ godot::ObjectID(owner.get_instance_id()), property, off, std::move(name) });
}

void EffectSurvey::begin() {
	readings_.clear();
	scattering_.clear();
	world_ = godot::ObjectID();
	for (std::size_t index = 0; index < EFFECTS; ++index) {
		readings_.push_back({ static_cast<VisualEffect>(index), FACTS[index].id, FACTS[index].label, {}, {} });
	}
	read_view();
	walk_.begin();
}

bool EffectSurvey::step() {
	if (walk_.under_way() && !walk_.step(NODES_A_STEP, [this](const godot::Node &node) -> std::int64_t {
			read_node(node);
			return godot::Object::cast_to<godot::GeometryInstance3D>(&node) != nullptr || godot::Object::cast_to<godot::GridMap>(&node) != nullptr ? MATERIAL_COST : 0;
		})) {
		return false;
	}
	return true;
}

std::vector<EffectReading> EffectSurvey::take() {
	// An effect of a compositor has a reading of its own, which says more than the one for all of them.
	const bool has_own = std::any_of(readings_.begin() + EFFECTS, readings_.end(), [](const EffectReading &reading) { return reading.effect == VisualEffect::COMPOSITOR; });
	if (has_own) {
		readings_.erase(readings_.begin() + static_cast<std::ptrdiff_t>(VisualEffect::COMPOSITOR));
	}
	return std::move(readings_);
}

void EffectSurvey::read_view() {
	using godot::Viewport;
	const godot::SceneTree *tree = running_tree();
	godot::Window *window = tree != nullptr ? tree->get_root() : nullptr;
	if (window == nullptr) {
		return;
	}
	if (window->get_msaa_3d() != Viewport::MSAA_DISABLED) {
		add(VisualEffect::MSAA, *window, "msaa_3d", Viewport::MSAA_DISABLED, name_of(*window, "msaa_3d"));
	}
	// A temporal upscaler mixes the frames itself, and the engine then does without TAA.
	const bool is_temporal = upscales_in_time(*window);
	if (window->is_using_taa() && is_temporal) {
		at(VisualEffect::TAA).note = "the upscaler does its work";
	} else if (window->is_using_taa()) {
		add(VisualEffect::TAA, *window, "use_taa", false, name_of(*window, "use_taa"));
	}
	if (window->get_screen_space_aa() != Viewport::SCREEN_SPACE_AA_DISABLED) {
		add(VisualEffect::SCREEN_AA, *window, "screen_space_aa", Viewport::SCREEN_SPACE_AA_DISABLED, name_of(*window, "screen_space_aa"));
	}
	if (window->get_scaling_3d_scale() != 1.0) {
		add(VisualEffect::UPSCALING, *window, "scaling_3d_scale", 1.0, name_of(*window, "scaling_3d_scale"));
	}
	if (asks_for_temporal(*window)) {
		// Else it would begin its work at full size.
		add(VisualEffect::UPSCALING, *window, "scaling_3d_mode", Viewport::SCALING_3D_MODE_BILINEAR, name_of(*window, "scaling_3d_mode"));
	}
	if (is_temporal && window->is_using_taa()) {
		// Else it would take the place of the upscaler.
		add(VisualEffect::UPSCALING, *window, "use_taa", false, name_of(*window, "use_taa"));
	}
	const godot::Ref<godot::Environment> environment = main_environment(*window);
	godot::Camera3D *camera = window->get_camera_3d();
	const godot::Ref<godot::World3D> world = window->find_world_3d();
	if (camera == nullptr || world.is_null()) {
		// A 2D game draws nothing of an environment but the glow over its canvas.
		if (environment.is_valid() && environment->get_background() == godot::Environment::BG_CANVAS && environment->is_glow_enabled()) {
			add(VisualEffect::GLOW, *environment.ptr(), "glow_enabled", false, std::string(ENVIRONMENT) + "glow_enabled");
		}
		return;
	}
	world_ = godot::ObjectID(world->get_instance_id());
	seen_layers_ = camera->get_cull_mask();
	if (environment.is_valid()) {
		constexpr std::array<std::pair<VisualEffect, const char *>, 7> SWITCHES{ {
				{ VisualEffect::SSAO, "ssao_enabled" },
				{ VisualEffect::SSIL, "ssil_enabled" },
				{ VisualEffect::SSR, "ssr_enabled" },
				{ VisualEffect::SDFGI, "sdfgi_enabled" },
				{ VisualEffect::GLOW, "glow_enabled" },
				{ VisualEffect::FOG, "fog_enabled" },
				{ VisualEffect::VOLUMETRIC_FOG, "volumetric_fog_enabled" },
		} };
		for (const auto &[effect, property] : SWITCHES) {
			if (environment->get(property)) {
				add(effect, *environment.ptr(), property, false, std::string(ENVIRONMENT) + property);
			}
		}
	}
	const godot::Ref<godot::CameraAttributes> own = camera->get_attributes();
	const godot::Ref<godot::CameraAttributes> attributes = own.is_valid() ? own : world->get_camera_attributes();
	if (godot::CameraAttributesPractical *practical = godot::Object::cast_to<godot::CameraAttributesPractical>(attributes.ptr())) {
		for (const char *property : { "dof_blur_far_enabled", "dof_blur_near_enabled" }) {
			if (practical->get(property)) {
				add(VisualEffect::DEPTH_OF_FIELD, *practical, property, false, std::string("the view's camera attributes:") + property);
			}
		}
	} else if (godot::Object::cast_to<godot::CameraAttributesPhysical>(attributes.ptr()) != nullptr) {
		at(VisualEffect::DEPTH_OF_FIELD).note = "a physical camera has no switch for it";
	}
	const godot::Ref<godot::Compositor> of_camera = camera->get_compositor();
	const godot::Ref<godot::Compositor> compositor = of_camera.is_valid() ? of_camera : compositor_of(*tree, *world.ptr());
	if (compositor.is_null()) {
		return;
	}
	const godot::TypedArray<godot::CompositorEffect> effects = compositor->get_compositor_effects();
	for (std::int64_t index = 0; index < effects.size(); ++index) {
		auto *effect = godot::Object::cast_to<godot::CompositorEffect>(effects[index]);
		if (effect == nullptr || !effect->get_enabled()) {
			continue;
		}
		const std::string name = class_of(*effect);
		const std::string id = std::string(facts_of(VisualEffect::COMPOSITOR).id) + ":" + name;
		const auto same = std::find_if(readings_.begin(), readings_.end(), [&id](const EffectReading &reading) { return reading.id == id; });
		EffectReading &reading = same != readings_.end() ? *same : readings_.emplace_back(EffectReading{ VisualEffect::COMPOSITOR, id, std::string(facts_of(VisualEffect::COMPOSITOR).label) + " " + name, {}, {} });
		reading.switches.push_back({ godot::ObjectID(effect->get_instance_id()), "enabled", false, "compositor effect " + std::to_string(index) + " (" + name + "):enabled" });
	}
}

void EffectSurvey::read_node(const godot::Node &node) {
	const auto *drawn = godot::Object::cast_to<godot::VisualInstance3D>(&node);
	const auto *map = godot::Object::cast_to<godot::GridMap>(&node);
	const godot::Node3D *placed = drawn != nullptr ? static_cast<const godot::Node3D *>(drawn) : map;
	if (placed == nullptr || !placed->is_inside_tree() || !placed->is_visible_in_tree() || ((drawn != nullptr ? drawn->get_layer_mask() : GRID_MAP_LAYERS) & seen_layers_) == 0) {
		return;
	}
	const godot::Ref<godot::World3D> world = placed->get_world_3d();
	if (world.is_null() || godot::ObjectID(world->get_instance_id()) != world_) {
		return;
	}
	read_scattering(node);
	if (drawn == nullptr) {
		return;
	}
	auto &owner = const_cast<godot::VisualInstance3D &>(*drawn);
	if (const auto *light = godot::Object::cast_to<godot::Light3D>(drawn)) {
		if (light->has_shadow()) {
			const bool is_sun = godot::Object::cast_to<godot::DirectionalLight3D>(light) != nullptr;
			add(is_sun ? VisualEffect::SUN_SHADOWS : VisualEffect::LAMP_SHADOWS, owner, "shadow_enabled", false, name_of(node, "shadow_enabled"));
		}
		return;
	}
	// Without a layer the renderer leaves a node out, as it does a hidden one. Its children stay, and no script is told.
	const auto leave_out = [&](VisualEffect effect) { add(effect, owner, "layers", 0, name_of(node, "layers")); };
	if (godot::Object::cast_to<godot::VoxelGI>(drawn) != nullptr) {
		leave_out(VisualEffect::VOXEL_GI);
	} else if (godot::Object::cast_to<godot::Decal>(drawn) != nullptr) {
		leave_out(VisualEffect::DECALS);
	} else if (godot::Object::cast_to<godot::ReflectionProbe>(drawn) != nullptr) {
		leave_out(VisualEffect::REFLECTION_PROBES);
	} else if (godot::Object::cast_to<godot::GPUParticles3D>(drawn) != nullptr || godot::Object::cast_to<godot::CPUParticles3D>(drawn) != nullptr) {
		leave_out(VisualEffect::PARTICLES);
	}
}

void EffectSurvey::read_scattering(const godot::Node &node) {
	if (at(VisualEffect::SUBSURFACE_SCATTERING).switches.empty() && scattering_.is_used_by(node)) {
		const godot::Variant quality = godot::ProjectSettings::get_singleton()->get_setting_with_override(SCATTER_SETTING);
		if (static_cast<std::int64_t>(quality) != godot::RenderingServer::SUB_SURFACE_SCATTERING_QUALITY_DISABLED) {
			at(VisualEffect::SUBSURFACE_SCATTERING).switches.push_back({ {}, {}, godot::RenderingServer::SUB_SURFACE_SCATTERING_QUALITY_DISABLED, "the renderer's quality of subsurface scattering, which ends as the project's setting" });
		}
	}
}

} // namespace gubbins
