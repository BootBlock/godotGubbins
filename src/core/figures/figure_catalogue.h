#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "core/gubbins_census.h"
#include "core/gubbins_sampler.h"
#include "core/gubbins_source.h"
#include "core/logic/value_format.h"

namespace gubbins {

class BoundByFeed;
class GubbinsHost;

/// What a figure id names: a value a row shows, a graph, a heading over a block of rows, or a text a row shows (a
/// verdict such as "Bound by").
enum class FigureKind : std::uint8_t {
	VALUE,
	GRAPH,
	HEADING,
	TEXT,
};

/// How a graph draws its series: each as a line, or stacked as filled areas (the parts of a frame).
enum class GraphStyle : std::uint8_t {
	LINE,
	STACKED,
};

/// Which figure of a sampled part a value reads.
enum class Statistic : std::uint8_t {
	LAST,
	MEAN,
	WORST,
	P50,
	P95,
	P99,
	LOW_1,
	LOW_01,
};

/// Where a value is read from.
enum class FigureSource : std::uint8_t {
	SAMPLER, ///< A statistic of a part of the frame (the sampler held).
	FRAMES_PER_SECOND, ///< Frames a second from the sampler's mean frame time.
	RENDER_GPU, ///< The viewport's measured GPU render time (its render-time probe held).
	RENDER_CPU, ///< The viewport's measured CPU render time (its render-time probe held).
	MONITOR, ///< An engine monitor (`Performance`).
	MACHINE_IN_USE, ///< The machine's physical memory in use (`GubbinsMachineMemory`, read on a worker).
	MACHINE_AVAILABLE, ///< The memory a new allocation can take without growing the swap.
	SOURCE_ROW, ///< A row of a registered `GubbinsSource`.
	BOUND_BY, ///< The "Bound by" verdict (`BoundByFeed`): its text, or 1 where its cause is `fact` (else 0).
	ENGINE_FACT, ///< A setting of the engine in force (`EngineFact`).
	CUSTOM_MONITOR, ///< A monitor the project added (`Performance.add_custom_monitor`), by its name.
	BUDGET, ///< The host's budget of a figure at the tier in force, read when the figure is resolved.
	CENSUS, ///< A count of the census of the scene tree (`GubbinsCensus::Count`, the census held).
	RENDER_INFO, ///< A count of the main viewport's last frame, by pass (`RenderingServer.viewport_get_render_info`).
};

/// The engine's settings in force that a figure reads.
enum class EngineFact : std::uint8_t {
	PHYSICS_INTERPOLATION, ///< 1 where the scene tree interpolates physics, else 0.
	PHYSICS_TICKS, ///< Physics steps a second.
	MAX_PHYSICS_STEPS, ///< The most physics steps a frame may run.
	MAX_FPS, ///< The frame cap, in frames a second (0 for none).
	VSYNC, ///< 1 where the vertical sync is on (in any mode), else 0.
	FRAME_CAP, ///< The host's frame cap, in milliseconds (0 for none).
	SDFGI, ///< 1 where the environment the main view draws with has SDFGI on, else 0.
	VOLUMETRIC_FOG, ///< 1 where that environment has volumetric fog on, else 0.
	SSIL, ///< 1 where that environment has screen-space indirect lighting on, else 0.
	GPU_INTEGRATED, ///< 1 where the graphics adapter is integrated, 0 where it is another known kind.
	RENDER_PIXELS, ///< The pixels the main view renders its 3D at (its size scaled by its 3D scale).
};

/// A figure as a view shows it, resolved once from its id when the view builds its layout (never per frame): how it
/// is read, how often, how it is written and banded, and its label and tooltip in the player's language.
struct Figure {
	FigureKind kind = FigureKind::VALUE;
	FigureSource source = FigureSource::MONITOR;
	GubbinsSampler::Part part = GubbinsSampler::PART_FRAME;
	Statistic statistic = Statistic::MEAN;
	/// An engine monitor (`Performance.Monitor`), an `EngineFact`, a "Bound by" cause (`logic::BoundCause`), a census
	/// count (`GubbinsCensus::Count`), or a render info's pass and kind (`render_info_key`).
	std::int32_t monitor = 0;
	/// A custom monitor's name.
	godot::StringName name;
	/// A budget's value, read when the figure was resolved.
	double constant = 0.0;
	/// What a monitor's reading is multiplied by (seconds to milliseconds, say).
	double scale = 1.0;
	logic::ValueUnit unit = logic::ValueUnit::NONE;
	std::int32_t precision = 0;
	/// The time between two reads of the value, in microseconds.
	std::int64_t interval_usec = 0;
	/// False for a figure where more is better (frames a second).
	bool higher_is_worse = true;
	/// The figure `GubbinsHost.budget` bands it by, or empty for none.
	godot::StringName budget;
	godot::String label;
	godot::String tooltip;

	/// A graph's series, one bit a `GubbinsSampler::Part`, and how it draws them.
	std::uint32_t series = 0;
	GraphStyle style = GraphStyle::LINE;
	/// A graph's height, in the view's units before its scale.
	float height = 0.0f;

	/// A source row's source and its index among the source's rows.
	godot::Ref<GubbinsSource> source_object;
	std::int32_t row = -1;

	/// Whether reading it needs the sampler held.
	bool needs_sampler() const {
		return kind == FigureKind::GRAPH || source == FigureSource::SAMPLER ||
				source == FigureSource::FRAMES_PER_SECOND || source == FigureSource::BOUND_BY;
	}
	/// Whether reading it needs the viewport's render-time probe held.
	bool needs_render_time() const {
		return kind != FigureKind::GRAPH && (source == FigureSource::RENDER_GPU || source == FigureSource::RENDER_CPU ||
													source == FigureSource::BOUND_BY);
	}
	/// Whether reading it needs a "Bound by" verdict fed (`FigureContext::bound_by`).
	bool needs_bound_by() const { return source == FigureSource::BOUND_BY; }
	/// Whether reading it needs the census of the scene tree held (`FigureContext::census`).
	bool needs_census() const { return source == FigureSource::CENSUS; }
};

/// What a read needs: the sampler, when held, the viewport whose render time is measured, the "Bound by" verdict its
/// reader feeds, when one does, and the census, when held.
struct FigureContext {
	const GubbinsSampler *sampler = nullptr;
	godot::RID viewport;
	const BoundByFeed *bound_by = nullptr;
	const GubbinsCensus *census = nullptr;
};

/// The rates figures are read at: frame figures four times a second, counts twice, the machine's memory once, and the
/// census's walks of the tree every two seconds.
inline constexpr std::int64_t FRAME_INTERVAL_USEC = 250'000;
inline constexpr std::int64_t COUNT_INTERVAL_USEC = 500'000;
inline constexpr std::int64_t MACHINE_INTERVAL_USEC = 1'000'000;
inline constexpr std::int64_t WALK_INTERVAL_USEC = GubbinsCensus::WALK_INTERVAL_USEC;

/// The main window's viewport: the view the render figures and the environment's settings are read from.
godot::RID main_viewport();

/// The figure `id` names, its text translated by `host`, or nothing for an id no one knows. A built-in id is a part
/// and a statistic (`frame.mean`, `work.p99`, `draw.low_1`), a named figure (`fps`, `gpu`, `draw_calls`,
/// `video_memory`), an engine setting (`physics_interpolation`, `physics_ticks`), the "Bound by" verdict (`bound_by`, a
/// text) or one of its causes (`bound_by.gpu`, 1 while it is the verdict), a budget (`budget.frame_ms`, the host's at
/// the tier in force), a graph (`graph.frame`, `graph.parts`) or a heading (`heading.timing`); a registered source's
/// row is `<source key>/<row id>`, and a project's custom monitor is its name (`game/enemies`).
std::optional<Figure> resolve_figure(std::string_view id, const GubbinsHost &host);

/// The value of `figure` now, or NAN when it cannot be read (its source is not held, or not read yet).
double read_figure(const Figure &figure, const FigureContext &context);

/// The id of each "Bound by" cause (`none`, `capped`, `gpu`, ...), in the order of `logic::BoundCause`.
std::string_view bound_by_cause_id(std::int32_t cause);

/// Every figure id there is: the built-in ones (with each "Bound by" cause, and no budget), then each registered
/// source's rows, then the project's custom monitors.
godot::PackedStringArray figure_ids();

/// Makes the rows of `source` figures named `<key>/<row id>`, in place of any source registered under `key`.
void register_figure_source(const godot::StringName &key, const godot::Ref<GubbinsSource> &source);
void unregister_figure_source(const godot::StringName &key);
/// The source registered under `key`, or null.
godot::Ref<GubbinsSource> figure_source(const godot::StringName &key);
/// A number that moves whenever a source is registered or unregistered, so a view rebuilds its layout only then.
std::int64_t figure_sources_revision();
/// Lets every registered source go; the library calls it as it unloads.
void clear_figure_sources();

} // namespace gubbins
