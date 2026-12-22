#include "core/run_environment.h"

#include <cmath>
#include <optional>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/rendering_server.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/gubbins_host.h"
#include "core/gubbins_machine_memory.h"
#include "core/headset_link.h"
#include "core/logic/hardware_class.h"
#include "core/text.h"

namespace gubbins {

namespace {

godot::String version_text(const godot::Dictionary &info) {
	return godot::String::num_int64(info.get("major", 0)) + "." + godot::String::num_int64(info.get("minor", 0)) + "." +
			godot::String::num_int64(info.get("patch", 0)) + " (" + godot::String(info.get("status", "")) + ")";
}

/// Whether the graphics adapter is integrated: the figure catalogue's own reading (`gpu_integrated`), or nothing where
/// the adapter does not say.
std::optional<bool> integrated_gpu(const GubbinsHost &host) {
	const std::optional<Figure> figure = resolve_figure("gpu_integrated", host);
	if (!figure.has_value()) {
		return std::nullopt;
	}
	const double value = read_figure(*figure, FigureContext{});
	if (std::isnan(value)) {
		return std::nullopt;
	}
	return value != 0.0;
}

} // namespace

RunEnvironment RunEnvironment::gather(const GubbinsHost &host) {
	godot::Engine *engine = godot::Engine::get_singleton();
	godot::OS *os = godot::OS::get_singleton();
	godot::RenderingServer *rendering = godot::RenderingServer::get_singleton();
	RunEnvironment environment;
	environment.engine = "Godot " + version_text(engine->get_version_info());
	environment.renderer = rendering->get_current_rendering_method();
	environment.platform = os->get_name() + ", " + engine->get_architecture_name();
	environment.cpu = string_of(logic::hardware_vendor(utf8_of(os->get_processor_name()))) + ", " +
			host.translate_filled("{count} logical cores", { { "count", os->get_processor_count() } });
	const std::optional<bool> integrated = integrated_gpu(host);
	environment.gpu = string_of(logic::hardware_vendor(utf8_of(rendering->get_video_adapter_vendor())));
	if (integrated.has_value()) {
		environment.gpu += ", " + host.translate(*integrated ? "integrated" : "discrete");
	}
	int64_t physical = GubbinsMachineMemory::physical_bytes();
	if (physical == GubbinsMachineMemory::UNKNOWN) {
		physical = GubbinsMachineMemory::physical_now();
	}
	const std::optional<int> tier = logic::memory_tier_gib(physical);
	environment.memory = tier.has_value() ? host.translate_filled("{size} GiB class", { { "size", *tier } }) :
											host.translate("unknown");
	if (const HeadsetLink *headset = headset_link()) {
		environment.headset = headset->describe(host);
	}
	return environment;
}

godot::Dictionary RunEnvironment::to_dictionary() const {
	godot::Dictionary fields;
	fields["engine"] = engine;
	fields["renderer"] = renderer;
	fields["platform"] = platform;
	fields["cpu"] = cpu;
	fields["gpu"] = gpu;
	fields["memory"] = memory;
	if (!headset.is_empty()) {
		fields["headset"] = headset;
	}
	return fields;
}

} // namespace gubbins
