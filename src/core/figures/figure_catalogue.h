#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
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

class FigureFamily;
class FigureFeed;
class GubbinsHost;

/// What a figure id names: a value a row shows, a graph, a heading over a block of rows, a text a row shows (a
/// verdict such as "Bound by"), a table (a family's, which its feed keeps: `FigureFeed::table`),
/// or the summary of the frame (its time, its state in words, and its parts against the budget).
enum class FigureKind : std::uint8_t {
	VALUE,
	GRAPH,
	HEADING,
	TEXT,
	TABLE,
	SUMMARY,
};

/// The id of the summary of the frame.
inline constexpr std::string_view FRAME_SUMMARY_ID = "summary.frame";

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
	MACHINE_PHYSICAL_FREE, ///< The machine's free physical memory (`GubbinsMachineMemory`, read on a worker).
	MACHINE_PHYSICAL, ///< The machine's physical memory.
	MACHINE_COMMIT_FREE, ///< The commit memory that a new allocation can still take.
	MACHINE_COMMIT_LIMIT, ///< The commit memory that the system can promise in all.
	SOURCE_ROW, ///< A row of a registered `GubbinsSource`.
	FAMILY, ///< A figure of a family a module adds (`FigureFamily`), read from its reader's feed of the family.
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
	PHYSICS_STEP, ///< The time between two physics steps, in milliseconds.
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
	/// An engine monitor (`Performance.Monitor`), an `EngineFact`, a census count (`GubbinsCensus::Count`), a render
	/// info's pass and kind (`render_info_key`), or what a family's figure is among its members (the family's own).
	std::int32_t monitor = 0;
	/// A custom monitor's name, or what a family's figure is of (a cost scope's name; the family's own).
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

	/// A graph's series, one bit a `GubbinsSampler::Part`, which it stacks.
	std::uint32_t series = 0;
	/// How many series a graph stacks.
	std::int32_t series_count() const { return std::popcount(series); }
	/// The place of `of` among the series of a graph, from the bottom, or -1 where it is none of them. A graph draws its series
	/// in the order of their parts.
	std::int32_t series_at(GubbinsSampler::Part of) const {
		const std::uint32_t bit = 1u << static_cast<std::uint32_t>(of);
		return (series & bit) != 0 ? std::popcount(series & (bit - 1u)) : -1;
	}

	/// A table's lines, its headings' and its note's among them, and its columns of values.
	std::int32_t table_lines = 0;
	std::int32_t table_columns = 0;

	/// A source row's source and its index among the source's rows.
	godot::Ref<GubbinsSource> source_object;
	std::int32_t row = -1;

	/// A family's figure: its family, which a module registered.
	const FigureFamily *family = nullptr;

	/// Whether it is the time of the whole frame, or the frames a second that come from it.
	bool is_frame_time() const {
		return source == FigureSource::FRAMES_PER_SECOND || (source == FigureSource::SAMPLER && part == GubbinsSampler::PART_FRAME);
	}
	/// Whether reading it needs the sampler held.
	bool needs_sampler() const;
	/// Whether reading it needs the viewport's render-time probe held.
	bool needs_render_time() const;
	/// Whether reading it needs the census of the scene tree held (`FigureContext::census`).
	bool needs_census() const { return source == FigureSource::CENSUS; }
};

/// What a read needs, as its reader holds it (`FigureHold`): the sampler, the viewport whose render time is measured
/// and the census, each when held, and the reader's feed of each family its figures belong to.
struct FigureContext {
	const GubbinsSampler *sampler = nullptr;
	godot::RID viewport;
	const GubbinsCensus *census = nullptr;
	std::span<const std::unique_ptr<FigureFeed>> feeds;
};

/// The feed of `family` among a reader's `feeds`, or null where it holds none.
FigureFeed *feed_of(std::span<const std::unique_ptr<FigureFeed>> feeds, const FigureFamily *family);

/// The rates figures are read at: frame figures four times a second, counts twice, the machine's memory once, and the
/// census's walks of the tree every two seconds.
inline constexpr std::int64_t FRAME_INTERVAL_USEC = 250'000;
inline constexpr std::int64_t COUNT_INTERVAL_USEC = 500'000;
inline constexpr std::int64_t MACHINE_INTERVAL_USEC = 1'000'000;
inline constexpr std::int64_t WALK_INTERVAL_USEC = GubbinsCensus::WALK_INTERVAL_USEC;

/// The main window's viewport: the view the render figures and the environment's settings are read from.
godot::RID main_viewport();

/// A family of figures a module of the library adds while it runs (`FigureFamily`): the id at its root and the module.
struct ModuleFigureFamily {
	std::string_view root;
	std::string_view module;
};

/// The families the library's modules add, known to the catalogue whether or not their module is built or runs, so
/// an id of one whose module does not run is told apart from an id no one knows (`figure_missing_module`). A module
/// registers its family only under a root reserved for it here.
inline constexpr std::array<ModuleFigureFamily, 9> MODULE_FIGURE_FAMILIES{ {
		{ "bound_by", "diagnose" },
		{ "log", "diagnose" },
		{ "scope", "capture" },
		{ "hitches", "capture" },
		{ "counter", "counters" },
		{ "gpu_pass", "gpu_passes" },
		{ "gpu_renderer_pass", "gpu_passes" },
		{ "gpu_passes", "gpu_passes" },
		{ "xr", "xr" },
} };

/// Whether `id` is at the root `root`: the root itself, or `<root>.<member>`.
bool in_family(std::string_view id, std::string_view root);

/// The figure `id` names, its text translated by `host`, or nothing for an id no one knows (or whose module does not
/// run). A built-in id is a part and a statistic (`frame.mean`, `work.p99`, `draw.low_1`), a named figure (`fps`,
/// `gpu`, `draw_calls`, `video_memory`), an engine setting (`physics_interpolation`, `physics_ticks`), a budget
/// (`budget.frame_ms`, the host's at the tier in force), a graph (`graph.frame`, `graph.parts`), the summary of the frame (`summary.frame`) or a heading
/// (`heading.timing`, and a module's, `heading.counters`, only while its family is registered); a module's family adds
/// its own (Diagnose's "Bound by" verdict, `bound_by`, a text, and its causes, `bound_by.gpu`, and the messages the
/// game prints, `log.per_second` and `log.per_frame`, with the functions that could print and do not,
/// `log.idle_hooks`; Capture's cost scopes, `scope.<name>`, `scope.<name>.calls` and their notes, and its hitches in the last minute, `hitches`; Counters' machine and process counters,
/// `counter.process_cpu`; GPU passes' times, `gpu_pass.<path>` and `gpu_renderer_pass.<path>`, and their table,
/// `gpu_passes`); a registered source's row is `<source key>/<row id>`, and a project's custom monitor is its name
/// (`game/enemies`).
std::optional<Figure> resolve_figure(std::string_view id, const GubbinsHost &host);

/// The name of `part` of the frame, translated by `host`.
godot::String part_name(GubbinsSampler::Part part, const GubbinsHost &host);

/// The module that adds the figure `id` while it runs, where that module is not running (switched off, or not built):
/// a reader leaves such a figure out quietly. Empty for an id that names a figure now, and for one no one knows.
std::string_view figure_missing_module(std::string_view id);

/// The value of `figure` now, or NAN when it cannot be read (its source is not held, or not read yet). The GPU's and
/// the render CPU's times read NAN until the view's measurement has a reading (the engine gives 0 before).
double read_figure(const Figure &figure, const FigureContext &context);

/// Every figure id there is: the built-in ones (and no budget), then each registered family's, then each registered
/// source's rows, then the project's custom monitors.
godot::PackedStringArray figure_ids();

/// Adds `family` to the catalogue as the module `module` starts; it must be the family `MODULE_FIGURE_FAMILIES`
/// reserves for that module. It stays registered until `unregister_figure_family`, so it outlives every reader.
void register_figure_family(std::string_view module, const FigureFamily &family);
/// Takes `family` out of the catalogue (nothing where it is not in it); its module calls it as the library unloads.
void unregister_figure_family(const FigureFamily &family);

/// Makes the rows of `source` figures named `<key>/<row id>`, in place of any source registered under `key`.
void register_figure_source(const godot::StringName &key, const godot::Ref<GubbinsSource> &source);
void unregister_figure_source(const godot::StringName &key);
/// The source registered under `key`, or null.
godot::Ref<GubbinsSource> figure_source(const godot::StringName &key);
/// A number that moves whenever the catalogue changes (a source or a module's family registered or unregistered), so a
/// reader rebuilds only then.
std::int64_t figure_catalogue_revision();
/// Lets every registered source go; the library calls it as it unloads.
void clear_figure_sources();

} // namespace gubbins
