#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/variant.hpp>

#include "core/logic/change_journal.h"
#include "core/tree_walk.h"

namespace gubbins {

/// The visual effects of the engine that a running game can switch. The order is that of their table.
enum class VisualEffect : std::uint8_t {
	SSAO,
	SSIL,
	SSR,
	SDFGI,
	VOXEL_GI,
	GLOW,
	FOG,
	VOLUMETRIC_FOG,
	DEPTH_OF_FIELD,
	SUN_SHADOWS,
	LAMP_SHADOWS,
	MSAA,
	TAA,
	SCREEN_AA,
	UPSCALING,
	SUBSURFACE_SCATTERING,
	DECALS,
	REFLECTION_PROBES,
	PARTICLES,
	COMPOSITOR,
	COUNT,
};

/// What is the same for an effect in every game.
struct EffectFacts {
	/// How an agent names it.
	const char *id;
	/// How a person reads it.
	const char *label;
	/// The frames after a switch until its time neither falls nor rises: what it keeps from earlier frames is then built.
	std::size_t settle_frames;
};
const EffectFacts &facts_of(VisualEffect effect);

/// One value whose change turns an effect off, or a part of it.
struct EffectSwitch {
	/// Null for the renderer itself.
	godot::ObjectID owner;
	godot::StringName property;
	godot::Variant off;
	/// How an answer names it.
	std::string name;
};
std::unique_ptr<logic::ChangePlace<godot::Variant>> place_of(const EffectSwitch &at);

/// An effect as the game has it now.
struct EffectReading {
	VisualEffect effect = VisualEffect::SSAO;
	/// `facts_of(effect).id`, with the class after it for an effect of a compositor.
	std::string id;
	std::string label;
	/// Empty for an effect that is off, and then `note` says why where that is not plain.
	std::vector<EffectSwitch> switches;
	std::string note;
};

/// Reads which effects the main view draws with. It looks at every node once, spread over frames. Nothing of it runs
/// before `begin`.
class EffectSurvey {
public:
	void begin();
	/// Goes on. Answers whether it is through.
	bool step();
	/// One for each effect, in the order of `VisualEffect`, and one for each class of compositor effect. Once it is through.
	std::vector<EffectReading> take() { return std::move(readings_); }

private:
	EffectReading &at(VisualEffect effect) { return readings_[static_cast<std::size_t>(effect)]; }
	void add(VisualEffect effect, godot::Object &owner, const char *property, const godot::Variant &off, std::string name);
	void read_view();
	void read_node(const godot::Node &node);
	bool scatters(const godot::Node &node);
	bool scatters(const godot::Ref<godot::Material> &material);

	std::vector<EffectReading> readings_;
	TreeWalk walk_;
	godot::ObjectID world_;
	std::uint32_t seen_layers_ = 0;
	/// The shaders that were read already, by whether they scatter light below the surface.
	std::unordered_map<std::uint64_t, bool> shaders_;
};

} // namespace gubbins
