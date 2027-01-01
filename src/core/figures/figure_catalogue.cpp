#include "core/figures/figure_catalogue.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <tuple>
#include <utility>
#include <vector>

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/environment.hpp>
#include <godot_cpp/classes/performance.hpp>
#include <godot_cpp/classes/rendering_device.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/figures/figure_family.h"
#include "core/gubbins_host.h"
#include "core/gubbins_machine_memory.h"
#include "core/logic/adapter_kind.h"
#include "core/running_tree.h"
#include "core/text.h"
#include "core/variant_number.h"

namespace gubbins {

namespace {

using godot::Performance;
using logic::ValueUnit;

constexpr double NOT_READ = std::numeric_limits<double>::quiet_NaN();

/// A part of the frame a statistic is read for: its id, its label and what it is.
struct PartEntry {
	std::string_view id;
	GubbinsSampler::Part part;
	std::string_view label;
	std::string_view tooltip;
	std::string_view budget;
};

/// The decimal places a part of the frame is written with, in milliseconds.
constexpr std::int32_t PART_PRECISION = 2;

constexpr std::array<PartEntry, 5> PARTS{ {
		{ "frame", GubbinsSampler::PART_FRAME, "Frame",
				"The whole frame, from one process step to the next: the work and any wait for the frame cap, vertical "
				"sync or the display.",
				"frame_ms" },
		{ "work", GubbinsSampler::PART_WORK, "Work",
				"Physics, process and draw together: what the main thread spent on the frame.", "work_ms" },
		{ "physics", GubbinsSampler::PART_PHYSICS, "Physics", "The frame's physics steps.", "physics_ms" },
		{ "process", GubbinsSampler::PART_PROCESS, "Process", "The frame's process step: scripts and nodes.",
				"process_ms" },
		{ "draw", GubbinsSampler::PART_DRAW, "Draw", "The frame's draw, on the main thread.", "draw_ms" },
} };

/// A statistic of a part: its id suffix, its label and what it is.
struct StatisticEntry {
	std::string_view id;
	Statistic statistic;
	std::string_view label;
	std::string_view tooltip;
};

constexpr std::array<StatisticEntry, 8> STATISTICS{ {
		{ "last", Statistic::LAST, "now", "The latest frame." },
		{ "mean", Statistic::MEAN, "mean", "The mean of the last 1,200 frames." },
		{ "worst", Statistic::WORST, "worst", "The longest of the last 1,200 frames." },
		{ "p50", Statistic::P50, "median", "Half of the last 1,200 frames took no longer." },
		{ "p95", Statistic::P95, "p95", "95 % of the last 1,200 frames took no longer." },
		{ "p99", Statistic::P99, "p99", "99 % of the last 1,200 frames took no longer." },
		{ "low_1", Statistic::LOW_1, "1 % low", "The mean of the slowest 1 % of the last 1,200 frames." },
		{ "low_01", Statistic::LOW_01, "0.1 % low", "The mean of the slowest 0.1 % of the last 1,200 frames." },
} };

/// A named value.
struct ValueEntry {
	std::string_view id;
	FigureSource source;
	std::int32_t monitor;
	double scale;
	ValueUnit unit;
	std::int32_t precision;
	std::int64_t interval_usec;
	bool higher_is_worse;
	std::string_view budget;
	std::string_view label;
	std::string_view tooltip;
};

constexpr ValueEntry monitor_entry(std::string_view id, Performance::Monitor monitor, ValueUnit unit,
		std::string_view budget, std::string_view label, std::string_view tooltip) {
	return { id, FigureSource::MONITOR, static_cast<std::int32_t>(monitor), 1.0, unit,
		unit == ValueUnit::BYTES ? 1 : 0, COUNT_INTERVAL_USEC, true, budget, label, tooltip };
}

constexpr ValueEntry fact_entry(std::string_view id, EngineFact fact, ValueUnit unit, std::int32_t precision,
		std::string_view label, std::string_view tooltip) {
	return { id, FigureSource::ENGINE_FACT, static_cast<std::int32_t>(fact), 1.0, unit, precision, COUNT_INTERVAL_USEC,
		true, "", label, tooltip };
}

constexpr ValueEntry census_entry(std::string_view id, GubbinsCensus::Count count, std::string_view budget,
		std::string_view label, std::string_view tooltip) {
	return { id, FigureSource::CENSUS, static_cast<std::int32_t>(count), 1.0, ValueUnit::COUNT, 0, WALK_INTERVAL_USEC, true,
		budget, label, tooltip };
}

using godot::RenderingServer;

/// The key a render info figure keeps in `Figure::monitor`: its pass and its kind of count.
constexpr std::int32_t render_info_key(
		RenderingServer::ViewportRenderInfoType type, RenderingServer::ViewportRenderInfo info) {
	return static_cast<std::int32_t>(type) * static_cast<std::int32_t>(RenderingServer::VIEWPORT_RENDER_INFO_MAX) +
			static_cast<std::int32_t>(info);
}

constexpr ValueEntry render_info_entry(std::string_view id, RenderingServer::ViewportRenderInfoType type,
		RenderingServer::ViewportRenderInfo info, std::string_view label, std::string_view tooltip) {
	return { id, FigureSource::RENDER_INFO, render_info_key(type, info), 1.0, ValueUnit::COUNT, 0, COUNT_INTERVAL_USEC,
		true, "", label, tooltip };
}

constexpr std::array<ValueEntry, 54> VALUES{ {
		{ "fps", FigureSource::FRAMES_PER_SECOND, 0, 1.0, ValueUnit::FRAMES_PER_SECOND, 0, FRAME_INTERVAL_USEC, false,
				"fps", "Frames a second", "Frames a second, from the mean frame time of the last 1,200 frames." },
		{ "gpu", FigureSource::RENDER_GPU, 0, 1.0, ValueUnit::MILLISECONDS, 2, FRAME_INTERVAL_USEC, true, "gpu_ms",
				"GPU", "The time the GPU spent drawing the viewport's last measured frame." },
		{ "render_cpu", FigureSource::RENDER_CPU, 0, 1.0, ValueUnit::MILLISECONDS, 2, FRAME_INTERVAL_USEC, true,
				"render_cpu_ms", "Render CPU",
				"The time the rendering server's CPU side spent preparing the viewport's last measured frame." },
		monitor_entry("static_memory", Performance::MEMORY_STATIC, ValueUnit::BYTES, "static_memory_bytes",
				"Engine memory", "The memory the engine's own allocator holds."),
		monitor_entry("video_memory", Performance::RENDER_VIDEO_MEM_USED, ValueUnit::BYTES, "video_memory_bytes",
				"Video memory", "The video memory the renderer holds: textures, buffers and the rest."),
		monitor_entry("texture_memory", Performance::RENDER_TEXTURE_MEM_USED, ValueUnit::BYTES, "texture_memory_bytes",
				"Texture memory", "The video memory textures hold."),
		monitor_entry("buffer_memory", Performance::RENDER_BUFFER_MEM_USED, ValueUnit::BYTES, "buffer_memory_bytes",
				"Buffer memory", "The video memory buffers hold."),
		monitor_entry("objects", Performance::OBJECT_COUNT, ValueUnit::COUNT, "objects", "Objects",
				"The objects alive: nodes, resources and every other object."),
		monitor_entry("resources", Performance::OBJECT_RESOURCE_COUNT, ValueUnit::COUNT, "resources", "Resources",
				"The resources loaded or made."),
		monitor_entry("nodes", Performance::OBJECT_NODE_COUNT, ValueUnit::COUNT, "nodes", "Nodes",
				"The nodes alive, in the scene tree or not."),
		monitor_entry("orphan_nodes", Performance::OBJECT_ORPHAN_NODE_COUNT, ValueUnit::COUNT, "orphan_nodes",
				"Orphan nodes", "Nodes outside the scene tree: a count that keeps rising is a leak."),
		monitor_entry("objects_drawn", Performance::RENDER_TOTAL_OBJECTS_IN_FRAME, ValueUnit::COUNT, "objects_drawn",
				"Objects drawn", "The objects the last frame drew, every pass counted."),
		monitor_entry("primitives", Performance::RENDER_TOTAL_PRIMITIVES_IN_FRAME, ValueUnit::COUNT, "primitives",
				"Primitives", "The triangles, lines and points the last frame drew, every pass counted."),
		monitor_entry("draw_calls", Performance::RENDER_TOTAL_DRAW_CALLS_IN_FRAME, ValueUnit::COUNT, "draw_calls",
				"Draw calls", "The draw calls of the last frame, every pass counted."),
		monitor_entry("physics_3d_active", Performance::PHYSICS_3D_ACTIVE_OBJECTS, ValueUnit::COUNT,
				"physics_3d_active", "3D bodies awake", "The 3D physics bodies awake (not sleeping)."),
		monitor_entry("physics_3d_pairs", Performance::PHYSICS_3D_COLLISION_PAIRS, ValueUnit::COUNT,
				"physics_3d_pairs", "3D collision pairs", "The pairs of 3D bodies the physics tests for contact."),
		monitor_entry("physics_3d_islands", Performance::PHYSICS_3D_ISLAND_COUNT, ValueUnit::COUNT,
				"physics_3d_islands", "3D islands", "The groups of touching 3D bodies the physics solves together."),
		monitor_entry("physics_2d_active", Performance::PHYSICS_2D_ACTIVE_OBJECTS, ValueUnit::COUNT,
				"physics_2d_active", "2D bodies awake", "The 2D physics bodies awake (not sleeping)."),
		monitor_entry("physics_2d_pairs", Performance::PHYSICS_2D_COLLISION_PAIRS, ValueUnit::COUNT,
				"physics_2d_pairs", "2D collision pairs", "The pairs of 2D bodies the physics tests for contact."),
		monitor_entry("physics_2d_islands", Performance::PHYSICS_2D_ISLAND_COUNT, ValueUnit::COUNT,
				"physics_2d_islands", "2D islands", "The groups of touching 2D bodies the physics solves together."),
		monitor_entry("navigation_maps", Performance::NAVIGATION_ACTIVE_MAPS, ValueUnit::COUNT, "navigation_maps",
				"Navigation maps", "The navigation maps in use, 2D and 3D."),
		monitor_entry("navigation_agents", Performance::NAVIGATION_AGENT_COUNT, ValueUnit::COUNT, "navigation_agents",
				"Navigation agents", "The navigation agents, 2D and 3D."),
		monitor_entry("navigation_polygons", Performance::NAVIGATION_POLYGON_COUNT, ValueUnit::COUNT,
				"navigation_polygons", "Navigation polygons", "The polygons of every navigation map, 2D and 3D."),
		monitor_entry("compiles_canvas", Performance::PIPELINE_COMPILATIONS_CANVAS, ValueUnit::COUNT,
				"compiles_canvas", "Canvas", "Pipelines compiled for 2D and the interface since the game started."),
		monitor_entry("compiles_mesh", Performance::PIPELINE_COMPILATIONS_MESH, ValueUnit::COUNT, "compiles_mesh",
				"Mesh", "Pipelines compiled as meshes loaded since the game started."),
		monitor_entry("compiles_surface", Performance::PIPELINE_COMPILATIONS_SURFACE, ValueUnit::COUNT,
				"compiles_surface", "Surface", "Pipelines compiled as surfaces were added since the game started."),
		monitor_entry("compiles_draw", Performance::PIPELINE_COMPILATIONS_DRAW, ValueUnit::COUNT, "compiles_draw",
				"While drawing",
				"Pipelines compiled while a frame was drawn, since the game started: each one can stall that frame."),
		monitor_entry("compiles_specialisation", Performance::PIPELINE_COMPILATIONS_SPECIALIZATION, ValueUnit::COUNT,
				"compiles_specialisation", "Specialisation",
				"Specialised pipelines compiled since the game started, on worker threads."),
		{ "audio_latency", FigureSource::MONITOR, static_cast<std::int32_t>(Performance::AUDIO_OUTPUT_LATENCY), 1000.0,
				ValueUnit::MILLISECONDS, 1, COUNT_INTERVAL_USEC, true, "audio_latency_ms", "Audio latency",
				"The audio output's latency." },
		{ "machine_physical_free", FigureSource::MACHINE_PHYSICAL_FREE, 0, 1.0, ValueUnit::BYTES, 1,
				MACHINE_INTERVAL_USEC, false, "machine_physical_free_bytes", "Free RAM",
				"The machine's physical memory that programs can take now. The system's cache of files counts as free." },
		{ "machine_physical", FigureSource::MACHINE_PHYSICAL, 0, 1.0, ValueUnit::BYTES, 1, MACHINE_INTERVAL_USEC, false,
				"machine_physical_bytes", "RAM", "The machine's physical memory." },
		{ "machine_commit_free", FigureSource::MACHINE_COMMIT_FREE, 0, 1.0, ValueUnit::BYTES, 1, MACHINE_INTERVAL_USEC,
				false, "machine_commit_free_bytes", "Free commit memory",
				"The memory that the system can still promise to programs, in RAM and in the page file. At 0, an "
				"allocation fails, also while RAM is free." },
		{ "machine_commit_limit", FigureSource::MACHINE_COMMIT_LIMIT, 0, 1.0, ValueUnit::BYTES, 1,
				MACHINE_INTERVAL_USEC, false, "machine_commit_limit_bytes", "Commit limit",
				"The most memory that the system can promise to all programs, in RAM and in the page file." },
		monitor_entry("streaming_texture_memory", Performance::RENDER_STREAMING_TEXTURE_MEM_USED, ValueUnit::BYTES,
				"streaming_texture_memory_bytes", "Streamed textures", "The video memory streamed textures hold."),
		fact_entry("physics_interpolation", EngineFact::PHYSICS_INTERPOLATION, ValueUnit::NONE, 0,
				"Physics interpolation",
				"1 where the scene tree interpolates physics between steps (smooth motion at any frame rate), else 0."),
		fact_entry("physics_ticks", EngineFact::PHYSICS_TICKS, ValueUnit::COUNT, 0, "Physics steps a second",
				"The physics steps the engine runs a second."),
		fact_entry("physics_step", EngineFact::PHYSICS_STEP, ValueUnit::MILLISECONDS, 2, "Physics step",
				"The time between two physics steps."),
		fact_entry("max_physics_steps", EngineFact::MAX_PHYSICS_STEPS, ValueUnit::COUNT, 0, "Physics steps a frame, most",
				"The most physics steps one frame may run to catch up."),
		fact_entry("max_fps", EngineFact::MAX_FPS, ValueUnit::FRAMES_PER_SECOND, 0, "Frame cap",
				"The frame cap the engine holds the game to (0 for none)."),
		fact_entry("vsync", EngineFact::VSYNC, ValueUnit::NONE, 0, "Vertical sync",
				"1 where the vertical sync is on, in any mode, else 0."),
		fact_entry("frame_cap", EngineFact::FRAME_CAP, ValueUnit::MILLISECONDS, 2, "Frame held to",
				"The shortest frame the game is held to by its frame cap or vertical sync (0 when uncapped)."),
		census_entry("nodes_processing", GubbinsCensus::COUNT_PROCESSING, "nodes_processing", "Nodes processing",
				"The nodes in the tree whose process or physics process runs each frame or step: counted by a walk of the "
				"tree every two seconds."),
		census_entry("nodes_physics_processing", GubbinsCensus::COUNT_PHYSICS_PROCESSING, "",
				"Nodes physics processing",
				"The nodes in the tree whose physics process runs each physics step: counted by a walk of the tree every "
				"two seconds."),
		census_entry("shadow_lights", GubbinsCensus::COUNT_SHADOW_LIGHTS, "", "Shadowed lights",
				"The 3D lights visible in the tree that cast shadows: counted by a walk of the tree every two seconds."),
		census_entry("voxel_gi", GubbinsCensus::COUNT_VOXEL_GI, "", "VoxelGI volumes",
				"The VoxelGI volumes visible in the tree: counted by a walk of the tree every two seconds."),
		render_info_entry("visible_draw_calls", RenderingServer::VIEWPORT_RENDER_INFO_TYPE_VISIBLE,
				RenderingServer::VIEWPORT_RENDER_INFO_DRAW_CALLS_IN_FRAME, "Draw calls, visible",
				"The draw calls of the main view's last frame that drew what the camera sees (no shadow, no 2D)."),
		render_info_entry("visible_primitives", RenderingServer::VIEWPORT_RENDER_INFO_TYPE_VISIBLE,
				RenderingServer::VIEWPORT_RENDER_INFO_PRIMITIVES_IN_FRAME, "Primitives, visible",
				"The primitives of the main view's last frame drawn for what the camera sees (no shadow, no 2D)."),
		render_info_entry("shadow_draw_calls", RenderingServer::VIEWPORT_RENDER_INFO_TYPE_SHADOW,
				RenderingServer::VIEWPORT_RENDER_INFO_DRAW_CALLS_IN_FRAME, "Draw calls, shadows",
				"The draw calls of the main view's last frame that drew shadow maps."),
		render_info_entry("shadow_primitives", RenderingServer::VIEWPORT_RENDER_INFO_TYPE_SHADOW,
				RenderingServer::VIEWPORT_RENDER_INFO_PRIMITIVES_IN_FRAME, "Primitives, shadows",
				"The primitives of the main view's last frame drawn into shadow maps."),
		fact_entry("sdfgi", EngineFact::SDFGI, ValueUnit::NONE, 0, "SDFGI",
				"1 where the environment the main view draws with has SDFGI (signed distance field global "
				"illumination) on, else 0."),
		fact_entry("volumetric_fog", EngineFact::VOLUMETRIC_FOG, ValueUnit::NONE, 0, "Volumetric fog",
				"1 where the environment the main view draws with has volumetric fog on, else 0."),
		fact_entry("ssil", EngineFact::SSIL, ValueUnit::NONE, 0, "SSIL",
				"1 where the environment the main view draws with has screen-space indirect lighting on, else 0."),
		fact_entry("gpu_integrated", EngineFact::GPU_INTEGRATED, ValueUnit::NONE, 0, "Integrated GPU",
				"1 where the graphics adapter is integrated with the processor, 0 where it is another kind; "
				"unmeasured where the renderer does not say."),
		fact_entry("render_pixels", EngineFact::RENDER_PIXELS, ValueUnit::COUNT, 0, "3D pixels",
				"The pixels the main view renders its 3D at: its size, scaled by its 3D resolution scale."),
} };

/// The prefix of the budgets' ids.
constexpr std::string_view BUDGET_PREFIX = "budget.";

/// A graph: its id, its series, which it stacks, and the budget it draws as a line.
struct GraphEntry {
	std::string_view id;
	std::uint32_t series;
	std::string_view budget;
	std::string_view label;
	std::string_view tooltip;
};

constexpr std::uint32_t bit_of(GubbinsSampler::Part part) {
	return 1u << static_cast<std::uint32_t>(part);
}

constexpr std::array<GraphEntry, 3> GRAPHS{ {
		{ "graph.frame", bit_of(GubbinsSampler::PART_FRAME), "frame_ms", "Frame time",
				"Each frame's time, newest on the right, against the frame budget." },
		{ "graph.work", bit_of(GubbinsSampler::PART_WORK), "work_ms", "Work",
				"Each frame's work (physics, process and draw), newest on the right, against the work budget." },
		{ "graph.parts",
				bit_of(GubbinsSampler::PART_PHYSICS) | bit_of(GubbinsSampler::PART_PROCESS) |
						bit_of(GubbinsSampler::PART_DRAW),
				"frame_ms", "Frame parts",
				"Each frame's physics, process and draw, stacked, newest on the right, against the frame budget." },
} };

/// A heading: its id, its text, and the root of the module's family whose block it heads (empty for the core's): a
/// module's heading is a figure only while its family is registered, so a layout leaves it out with its block.
struct HeadingEntry {
	std::string_view id;
	std::string_view text;
	std::string_view family;
};

constexpr std::array<HeadingEntry, 11> HEADINGS{ {
		{ "heading.timing", "Timing", {} },
		{ "heading.rendering", "Rendering", {} },
		{ "heading.memory", "Memory", {} },
		{ "heading.objects", "Objects", {} },
		{ "heading.physics", "Physics", {} },
		{ "heading.navigation", "Navigation", {} },
		{ "heading.pipelines", "Pipeline compiles", {} },
		{ "heading.machine", "Machine", {} },
		{ "heading.counters", "Counters", "counter" },
		{ "heading.gpu_passes", "GPU passes", "gpu_passes" },
		{ "heading.xr", "Headset", "xr" },
} };

/// The registered sources, in the order they were registered.
struct RegisteredSource {
	godot::StringName key;
	godot::Ref<GubbinsSource> source;
};

std::vector<RegisteredSource> &sources() {
	static std::vector<RegisteredSource> held;
	return held;
}

/// The families the running modules registered.
std::vector<const FigureFamily *> &families() {
	static std::vector<const FigureFamily *> held;
	return held;
}

std::int64_t &catalogue_revision() {
	static std::int64_t revision = 0;
	return revision;
}

/// The registered family whose root `id` is at, or null.
const FigureFamily *family_of(std::string_view id) {
	for (const FigureFamily *family : families()) {
		if (in_family(id, family->root())) {
			return family;
		}
	}
	return nullptr;
}

/// The heading `id` names, or null.
const HeadingEntry *heading_of(std::string_view id) {
	const auto found =
			std::find_if(HEADINGS.begin(), HEADINGS.end(), [id](const HeadingEntry &heading) { return heading.id == id; });
	return found != HEADINGS.end() ? &*found : nullptr;
}

/// Whether `heading` is a figure now: the core's always, a module's while its family is registered.
bool heading_shown(const HeadingEntry &heading) {
	return heading.family.empty() || family_of(heading.family) != nullptr;
}

godot::String translated(const GubbinsHost &host, std::string_view text) {
	return host.translate(godot::StringName(string_of(text)));
}

std::optional<Figure> resolve_sampled(std::string_view id, const GubbinsHost &host) {
	const std::size_t dot = id.find('.');
	if (dot == std::string_view::npos) {
		return std::nullopt;
	}
	const std::string_view part_id = id.substr(0, dot);
	const std::string_view statistic_id = id.substr(dot + 1);
	for (const PartEntry &part : PARTS) {
		if (part.id != part_id) {
			continue;
		}
		for (const StatisticEntry &statistic : STATISTICS) {
			if (statistic.id != statistic_id) {
				continue;
			}
			Figure figure;
			figure.source = FigureSource::SAMPLER;
			figure.part = part.part;
			figure.statistic = statistic.statistic;
			figure.unit = ValueUnit::MILLISECONDS;
			figure.precision = PART_PRECISION;
			figure.interval_usec = FRAME_INTERVAL_USEC;
			figure.budget = godot::StringName(string_of(part.budget));
			figure.label = translated(host, part.label) + " " + translated(host, statistic.label);
			figure.tooltip = translated(host, part.tooltip) + "\n" + translated(host, statistic.tooltip);
			return figure;
		}
	}
	return std::nullopt;
}

std::optional<Figure> resolve_source_row(std::string_view id, const GubbinsHost &host) {
	const std::size_t slash = id.find('/');
	if (slash == std::string_view::npos) {
		return std::nullopt;
	}
	const godot::Ref<GubbinsSource> source = figure_source(godot::StringName(string_of(id.substr(0, slash))));
	if (source.is_null()) {
		return std::nullopt;
	}
	const godot::StringName row_id(string_of(id.substr(slash + 1)));
	const godot::TypedArray<GubbinsRowSpec> rows = source->get_rows();
	for (int64_t index = 0; index < rows.size(); ++index) {
		const godot::Ref<GubbinsRowSpec> spec = rows[index];
		if (spec.is_null() || spec->get_id() != row_id) {
			continue;
		}
		Figure figure;
		figure.source = FigureSource::SOURCE_ROW;
		figure.source_object = source;
		figure.row = static_cast<std::int32_t>(index);
		figure.unit = static_cast<ValueUnit>(spec->get_unit());
		figure.precision = spec->get_precision();
		figure.higher_is_worse = spec->get_unit() != GubbinsRowSpec::UNIT_FRAMES_PER_SECOND;
		figure.interval_usec = source->get_interval_usec();
		figure.budget = spec->get_budget_figure();
		figure.label = host.translate(spec->get_label_key());
		if (!spec->get_tooltip_key().is_empty()) {
			figure.tooltip = host.translate(spec->get_tooltip_key());
		}
		return figure;
	}
	return std::nullopt;
}

/// How a budget is written and what it is called: as the figure it budgets is (the one whose `budget` names it: a part of the frame, a
/// named figure or a registered source's row), so a count's budget is a count, "1,000"; a budget no figure names by
/// its name's suffix, `_ms` in milliseconds and `_bytes` in bytes, else as a bare number.
std::tuple<ValueUnit, std::int32_t, godot::String> budget_format(std::string_view budget, const GubbinsHost &host) {
	for (const PartEntry &part : PARTS) {
		if (part.budget == budget) {
			return { ValueUnit::MILLISECONDS, PART_PRECISION, translated(host, part.label) };
		}
	}
	for (const ValueEntry &entry : VALUES) {
		if (entry.budget == budget) {
			return { entry.unit, entry.precision, translated(host, entry.label) };
		}
	}
	const godot::StringName name(string_of(budget));
	for (const RegisteredSource &registered : sources()) {
		const godot::TypedArray<GubbinsRowSpec> rows = registered.source->get_rows();
		for (int64_t index = 0; index < rows.size(); ++index) {
			const godot::Ref<GubbinsRowSpec> spec = rows[index];
			if (spec.is_valid() && spec->get_budget_figure() == name) {
				return { static_cast<ValueUnit>(spec->get_unit()), spec->get_precision(),
					host.translate(spec->get_label_key()) };
			}
		}
	}
	if (budget.ends_with("_ms")) {
		return { ValueUnit::MILLISECONDS, PART_PRECISION, string_of(budget) };
	}
	if (budget.ends_with("_bytes")) {
		return { ValueUnit::BYTES, 1, string_of(budget) };
	}
	return { ValueUnit::NONE, 2, string_of(budget) };
}

std::optional<Figure> resolve_budget(std::string_view id, const GubbinsHost &host) {
	if (!id.starts_with(BUDGET_PREFIX) || id.size() == BUDGET_PREFIX.size()) {
		return std::nullopt;
	}
	const std::string_view budget = id.substr(BUDGET_PREFIX.size());
	Figure figure;
	figure.source = FigureSource::BUDGET;
	figure.constant = host.budget(godot::StringName(string_of(budget)), host.tier_name());
	godot::String budgeted;
	std::tie(figure.unit, figure.precision, budgeted) = budget_format(budget, host);
	figure.interval_usec = COUNT_INTERVAL_USEC;
	figure.label = host.translate_filled("{figure} budget", { { "figure", budgeted } });
	figure.tooltip = translated(host, "The host's budget of this figure at the graphics tier in force.");
	return figure;
}

std::optional<Figure> resolve_custom_monitor(std::string_view id) {
	Performance *performance = Performance::get_singleton();
	const godot::StringName name(string_of(id));
	if (!performance->has_custom_monitor(name)) {
		return std::nullopt;
	}
	Figure figure;
	figure.source = FigureSource::CUSTOM_MONITOR;
	figure.name = name;
	figure.unit = ValueUnit::NONE;
	figure.precision = 2;
	figure.interval_usec = COUNT_INTERVAL_USEC;
	figure.label = string_of(id);
	// The monitor's own type says how it is written: a quantity, bytes, or seconds (shown in milliseconds).
	const godot::TypedArray<godot::StringName> names = performance->get_custom_monitor_names();
	const godot::PackedInt32Array types = performance->get_custom_monitor_types();
	const int64_t index = names.find(name);
	if (index >= 0 && index < types.size()) {
		switch (static_cast<Performance::MonitorType>(types[index])) {
			case Performance::MONITOR_TYPE_MEMORY:
				figure.unit = ValueUnit::BYTES;
				figure.precision = 1;
				break;
			case Performance::MONITOR_TYPE_TIME:
				figure.unit = ValueUnit::MILLISECONDS;
				figure.scale = 1000.0;
				break;
			default:
				break;
		}
	}
	return figure;
}

const godot::Window *main_window() {
	const godot::SceneTree *tree = running_tree();
	return tree != nullptr ? tree->get_root() : nullptr;
}

/// The environment the main view draws with: its camera's own, else its world's, else its world's fallback; null where
/// it has none (a 2D game), whose 3D settings then read as off.
godot::Ref<godot::Environment> main_environment(const godot::Window &window) {
	if (const godot::Camera3D *camera = window.get_camera_3d()) {
		if (godot::Ref<godot::Environment> own = camera->get_environment(); own.is_valid()) {
			return own;
		}
	}
	const godot::Ref<godot::World3D> world = window.find_world_3d();
	if (world.is_null()) {
		return {};
	}
	const godot::Ref<godot::Environment> environment = world->get_environment();
	return environment.is_valid() ? environment : world->get_fallback_environment();
}

double read_environment_fact(EngineFact fact) {
	const godot::Window *window = main_window();
	if (window == nullptr) {
		return NOT_READ;
	}
	const godot::Ref<godot::Environment> environment = main_environment(*window);
	if (environment.is_null()) {
		return 0.0;
	}
	switch (fact) {
		case EngineFact::SDFGI:
			return environment->is_sdfgi_enabled() ? 1.0 : 0.0;
		case EngineFact::VOLUMETRIC_FOG:
			return environment->is_volumetric_fog_enabled() ? 1.0 : 0.0;
		default:
			return environment->is_ssil_enabled() ? 1.0 : 0.0;
	}
}

using godot::RenderingDevice;
static_assert(static_cast<int>(logic::AdapterKind::OTHER) == RenderingDevice::DEVICE_TYPE_OTHER);
static_assert(static_cast<int>(logic::AdapterKind::INTEGRATED_GPU) == RenderingDevice::DEVICE_TYPE_INTEGRATED_GPU);
static_assert(static_cast<int>(logic::AdapterKind::DISCRETE_GPU) == RenderingDevice::DEVICE_TYPE_DISCRETE_GPU);
static_assert(static_cast<int>(logic::AdapterKind::VIRTUAL_GPU) == RenderingDevice::DEVICE_TYPE_VIRTUAL_GPU);
static_assert(static_cast<int>(logic::AdapterKind::CPU) == RenderingDevice::DEVICE_TYPE_CPU);

double read_render_pixels() {
	const godot::Window *window = main_window();
	if (window == nullptr) {
		return NOT_READ;
	}
	const godot::Vector2 size = window->get_visible_rect().size;
	const auto scale = static_cast<double>(window->get_scaling_3d_scale());
	return std::round(static_cast<double>(size.x) * scale) * std::round(static_cast<double>(size.y) * scale);
}

double read_render_info(std::int32_t key) {
	const godot::RID viewport = main_viewport();
	if (!viewport.is_valid()) {
		return NOT_READ;
	}
	constexpr auto kinds = static_cast<std::int32_t>(RenderingServer::VIEWPORT_RENDER_INFO_MAX);
	return static_cast<double>(RenderingServer::get_singleton()->viewport_get_render_info(viewport,
			static_cast<RenderingServer::ViewportRenderInfoType>(key / kinds),
			static_cast<RenderingServer::ViewportRenderInfo>(key % kinds)));
}

double read_fact(EngineFact fact) {
	godot::Engine *engine = godot::Engine::get_singleton();
	switch (fact) {
		case EngineFact::PHYSICS_INTERPOLATION: {
			const godot::SceneTree *tree = running_tree();
			return tree != nullptr ? (tree->is_physics_interpolation_enabled() ? 1.0 : 0.0) : NOT_READ;
		}
		case EngineFact::PHYSICS_TICKS:
			return static_cast<double>(engine->get_physics_ticks_per_second());
		case EngineFact::PHYSICS_STEP:
			return 1000.0 / static_cast<double>(engine->get_physics_ticks_per_second());
		case EngineFact::MAX_PHYSICS_STEPS:
			return static_cast<double>(engine->get_max_physics_steps_per_frame());
		case EngineFact::MAX_FPS:
			return static_cast<double>(engine->get_max_fps());
		case EngineFact::VSYNC:
			return godot::DisplayServer::get_singleton()->window_get_vsync_mode() !=
							godot::DisplayServer::VSYNC_DISABLED ?
					1.0 :
					0.0;
		case EngineFact::FRAME_CAP:
			return GubbinsHost::get_installed()->frame_cap_ms();
		case EngineFact::SDFGI:
		case EngineFact::VOLUMETRIC_FOG:
		case EngineFact::SSIL:
			return read_environment_fact(fact);
		case EngineFact::GPU_INTEGRATED:
			return logic::integrated_gpu_figure(
					static_cast<std::int32_t>(RenderingServer::get_singleton()->get_video_adapter_type()));
		case EngineFact::RENDER_PIXELS:
			return read_render_pixels();
	}
	return NOT_READ;
}

double read_sampled(const Figure &figure, const GubbinsSampler &sampler) {
	const logic::RollingStats &rolling = sampler.rolling(figure.part);
	if (rolling.count() == 0) {
		return NOT_READ;
	}
	switch (figure.statistic) {
		case Statistic::LAST:
			return static_cast<double>(sampler.history(figure.part).newest());
		case Statistic::MEAN:
			return rolling.mean();
		case Statistic::WORST:
			return static_cast<double>(rolling.worst());
		case Statistic::P50:
			return static_cast<double>(rolling.percentile(0.5));
		case Statistic::P95:
			return static_cast<double>(rolling.percentile(0.95));
		case Statistic::P99:
			return static_cast<double>(rolling.percentile(0.99));
		case Statistic::LOW_1:
			return static_cast<double>(rolling.low(0.01));
		case Statistic::LOW_01:
			return static_cast<double>(rolling.low(0.001));
	}
	return NOT_READ;
}

double known_or_not_read(int64_t bytes) {
	return bytes == GubbinsMachineMemory::UNKNOWN ? NOT_READ : static_cast<double>(bytes);
}

/// A view's measured render time, in milliseconds: the engine reads 0 until the view's measurement has a reading, so 0
/// is unmeasured, never a time.
double measured_or_not_read(double ms) {
	return ms > 0.0 ? ms : NOT_READ;
}

} // namespace

static_assert(static_cast<int>(ValueUnit::NONE) == GubbinsRowSpec::UNIT_NONE);
static_assert(static_cast<int>(ValueUnit::MILLISECONDS) == GubbinsRowSpec::UNIT_MILLISECONDS);
static_assert(static_cast<int>(ValueUnit::COUNT) == GubbinsRowSpec::UNIT_COUNT);
static_assert(static_cast<int>(ValueUnit::BYTES) == GubbinsRowSpec::UNIT_BYTES);
static_assert(static_cast<int>(ValueUnit::PERCENT) == GubbinsRowSpec::UNIT_PERCENT);
static_assert(static_cast<int>(ValueUnit::FRAMES_PER_SECOND) == GubbinsRowSpec::UNIT_FRAMES_PER_SECOND);

std::optional<Figure> resolve_figure(std::string_view id, const GubbinsHost &host) {
	for (const ValueEntry &entry : VALUES) {
		if (entry.id != id) {
			continue;
		}
		Figure figure;
		figure.source = entry.source;
		figure.monitor = entry.monitor;
		figure.scale = entry.scale;
		figure.unit = entry.unit;
		figure.precision = entry.precision;
		figure.interval_usec = entry.interval_usec;
		figure.higher_is_worse = entry.higher_is_worse;
		figure.budget = godot::StringName(string_of(entry.budget));
		figure.label = translated(host, entry.label);
		figure.tooltip = translated(host, entry.tooltip);
		return figure;
	}
	for (const GraphEntry &entry : GRAPHS) {
		if (entry.id != id) {
			continue;
		}
		Figure figure;
		figure.kind = FigureKind::GRAPH;
		figure.source = FigureSource::SAMPLER;
		figure.unit = ValueUnit::MILLISECONDS;
		figure.precision = 2;
		figure.interval_usec = FRAME_INTERVAL_USEC;
		figure.series = entry.series;
		figure.budget = godot::StringName(string_of(entry.budget));
		figure.label = translated(host, entry.label);
		figure.tooltip = translated(host, entry.tooltip);
		return figure;
	}
	if (id == FRAME_SUMMARY_ID) {
		Figure figure;
		figure.kind = FigureKind::SUMMARY;
		figure.source = FigureSource::SAMPLER;
		figure.unit = ValueUnit::MILLISECONDS;
		figure.precision = 2;
		figure.interval_usec = FRAME_INTERVAL_USEC;
		figure.budget = "frame_ms";
		figure.label = translated(host, "Frame time");
		figure.tooltip = translated(host, "The mean frame, how it stands against the frame budget, and the parts of its work.");
		return figure;
	}
	if (const HeadingEntry *heading = heading_of(id)) {
		if (!heading_shown(*heading)) {
			return std::nullopt;
		}
		Figure figure;
		figure.kind = FigureKind::HEADING;
		figure.label = translated(host, heading->text);
		return figure;
	}
	if (const FigureFamily *family = family_of(id)) {
		return family->resolve(id, host);
	}
	if (std::optional<Figure> budget = resolve_budget(id, host)) {
		return budget;
	}
	if (std::optional<Figure> sampled = resolve_sampled(id, host)) {
		return sampled;
	}
	if (std::optional<Figure> row = resolve_source_row(id, host)) {
		return row;
	}
	return resolve_custom_monitor(id);
}

godot::RID main_viewport() {
	const godot::Window *window = main_window();
	return window != nullptr ? window->get_viewport_rid() : godot::RID();
}

bool in_family(std::string_view id, std::string_view root) {
	return id.starts_with(root) && (id.size() == root.size() || id[root.size()] == '.');
}

bool Figure::needs_sampler() const {
	return kind == FigureKind::GRAPH || source == FigureSource::SAMPLER || source == FigureSource::FRAMES_PER_SECOND ||
			(source == FigureSource::FAMILY && family != nullptr && family->needs().sampler);
}

bool Figure::needs_render_time() const {
	return kind != FigureKind::GRAPH &&
			(source == FigureSource::RENDER_GPU || source == FigureSource::RENDER_CPU ||
					(source == FigureSource::FAMILY && family != nullptr && family->needs().render_time));
}

FigureFeed *feed_of(std::span<const std::unique_ptr<FigureFeed>> feeds, const FigureFamily *family) {
	for (const std::unique_ptr<FigureFeed> &feed : feeds) {
		if (&feed->family() == family) {
			return feed.get();
		}
	}
	return nullptr;
}

std::string_view figure_missing_module(std::string_view id) {
	if (const HeadingEntry *heading = heading_of(id)) {
		// A module's heading is missing with its family.
		if (heading_shown(*heading)) {
			return {};
		}
		id = heading->family;
	}
	if (family_of(id) != nullptr) {
		return {};
	}
	for (const ModuleFigureFamily &reserved : MODULE_FIGURE_FAMILIES) {
		if (in_family(id, reserved.root)) {
			return reserved.module;
		}
	}
	return {};
}

double read_figure(const Figure &figure, const FigureContext &context) {
	switch (figure.source) {
		case FigureSource::SAMPLER:
			return context.sampler != nullptr ? read_sampled(figure, *context.sampler) : NOT_READ;
		case FigureSource::FRAMES_PER_SECOND: {
			if (context.sampler == nullptr) {
				return NOT_READ;
			}
			const double mean_ms = context.sampler->rolling(GubbinsSampler::PART_FRAME).mean();
			return mean_ms > 0.0 ? 1000.0 / mean_ms : NOT_READ;
		}
		case FigureSource::RENDER_GPU:
			return context.viewport.is_valid() ?
					measured_or_not_read(RenderingServer::get_singleton()->viewport_get_measured_render_time_gpu(
							context.viewport)) :
					NOT_READ;
		case FigureSource::RENDER_CPU:
			return context.viewport.is_valid() ?
					measured_or_not_read(RenderingServer::get_singleton()->viewport_get_measured_render_time_cpu(
							context.viewport)) :
					NOT_READ;
		case FigureSource::MONITOR:
			return Performance::get_singleton()->get_monitor(static_cast<Performance::Monitor>(figure.monitor)) *
					figure.scale;
		case FigureSource::MACHINE_PHYSICAL_FREE:
			return known_or_not_read(GubbinsMachineMemory::physical_free_bytes());
		case FigureSource::MACHINE_PHYSICAL:
			return known_or_not_read(GubbinsMachineMemory::physical_bytes());
		case FigureSource::MACHINE_COMMIT_FREE:
			return known_or_not_read(GubbinsMachineMemory::commit_free_bytes());
		case FigureSource::MACHINE_COMMIT_LIMIT:
			return known_or_not_read(GubbinsMachineMemory::commit_limit_bytes());
		case FigureSource::SOURCE_ROW: {
			if (figure.source_object.is_null()) {
				return NOT_READ;
			}
			const godot::PackedFloat64Array &values = figure.source_object->values();
			return figure.row >= 0 && figure.row < values.size() ? values[figure.row] : NOT_READ;
		}
		case FigureSource::FAMILY: {
			const FigureFeed *feed = feed_of(context.feeds, figure.family);
			return feed != nullptr ? feed->value(figure) : NOT_READ;
		}
		case FigureSource::ENGINE_FACT:
			return read_fact(static_cast<EngineFact>(figure.monitor));
		case FigureSource::CUSTOM_MONITOR:
			return number_or_nan(Performance::get_singleton()->get_custom_monitor(figure.name)) * figure.scale;
		case FigureSource::BUDGET:
			return figure.constant;
		case FigureSource::CENSUS:
			return context.census != nullptr ?
					context.census->count(static_cast<GubbinsCensus::Count>(figure.monitor)) :
					NOT_READ;
		case FigureSource::RENDER_INFO:
			return read_render_info(figure.monitor);
	}
	return NOT_READ;
}

godot::PackedStringArray figure_ids() {
	godot::PackedStringArray ids;
	for (const HeadingEntry &heading : HEADINGS) {
		if (heading_shown(heading)) {
			ids.push_back(string_of(heading.id));
		}
	}
	for (const PartEntry &part : PARTS) {
		for (const StatisticEntry &statistic : STATISTICS) {
			ids.push_back(string_of(part.id) + "." + string_of(statistic.id));
		}
	}
	for (const ValueEntry &entry : VALUES) {
		ids.push_back(string_of(entry.id));
	}
	for (const GraphEntry &entry : GRAPHS) {
		ids.push_back(string_of(entry.id));
	}
	for (const FigureFamily *family : families()) {
		family->list_ids(ids);
	}
	for (const RegisteredSource &registered : sources()) {
		const godot::TypedArray<GubbinsRowSpec> rows = registered.source->get_rows();
		for (int64_t index = 0; index < rows.size(); ++index) {
			const godot::Ref<GubbinsRowSpec> spec = rows[index];
			if (spec.is_valid()) {
				ids.push_back(godot::String(registered.key) + "/" + godot::String(spec->get_id()));
			}
		}
	}
	const godot::TypedArray<godot::StringName> monitors = Performance::get_singleton()->get_custom_monitor_names();
	for (int64_t index = 0; index < monitors.size(); ++index) {
		ids.push_back(godot::String(godot::StringName(monitors[index])));
	}
	return ids;
}

void register_figure_source(const godot::StringName &key, const godot::Ref<GubbinsSource> &source) {
	unregister_figure_source(key);
	if (source.is_valid()) {
		sources().push_back({ key, source });
	}
	++catalogue_revision();
}

void unregister_figure_source(const godot::StringName &key) {
	std::vector<RegisteredSource> &held = sources();
	for (auto it = held.begin(); it != held.end(); ++it) {
		if (it->key == key) {
			held.erase(it);
			++catalogue_revision();
			return;
		}
	}
}

godot::Ref<GubbinsSource> figure_source(const godot::StringName &key) {
	for (const RegisteredSource &registered : sources()) {
		if (registered.key == key) {
			return registered.source;
		}
	}
	return godot::Ref<GubbinsSource>();
}

std::int64_t figure_catalogue_revision() {
	return catalogue_revision();
}

void clear_figure_sources() {
	sources().clear();
	sources().shrink_to_fit();
	++catalogue_revision();
}

void register_figure_family(std::string_view module, const FigureFamily &family) {
	const bool reserved = std::any_of(MODULE_FIGURE_FAMILIES.begin(), MODULE_FIGURE_FAMILIES.end(),
			[&](const ModuleFigureFamily &entry) { return entry.root == family.root() && entry.module == module; });
	ERR_FAIL_COND_MSG(!reserved,
			"godotGubbins: a module registered a family of figures whose root is not reserved for it "
			"(MODULE_FIGURE_FAMILIES).");
	std::vector<const FigureFamily *> &held = families();
	if (std::find(held.begin(), held.end(), &family) == held.end()) {
		held.push_back(&family);
		++catalogue_revision();
	}
}

void unregister_figure_family(const FigureFamily &family) {
	std::vector<const FigureFamily *> &held = families();
	const auto found = std::find(held.begin(), held.end(), &family);
	if (found != held.end()) {
		held.erase(found);
		++catalogue_revision();
	}
}

} // namespace gubbins
