#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include <godot_cpp/classes/ref.hpp>

#include "core/figures/windowed_figures.h"
#include "core/gubbins_probes.h"
#include "modules/diagnose/metric_feed.h"

namespace gubbins {

class GubbinsHost;

/// The metrics of the running game, from the figure catalogue (the one authority a row and a rule both read): every
/// figure id a layout can name (with `bound_by.<cause>`, `budget.<figure>` and the project's custom monitors), each
/// read over the diagnose window as `WindowedFigures` says.
///
/// It holds what its figures need (the sampler, the main view's render-time probe, the census of the tree, the sources
/// it reads and the feed of each module family, such as "Bound by") only while its diagnosis is held.
class LiveMetrics : public MetricFeed {
public:
	/// The probes it holds through, and the host whose budgets and labels the figures read (`set_probes`, `set_host`
	/// before the rules compile).
	void set_probes(const godot::Ref<GubbinsProbes> &probes) { figures_.set_probes(probes); }
	void set_host(const godot::Ref<GubbinsHost> &host) { figures_.set_host(host); }

	std::optional<std::uint32_t> resolve(std::string_view id) override { return figures_.resolve(id); }
	void clear_slots() override { figures_.clear(); }
	std::size_t slot_count() const override { return figures_.size(); }
	std::string slot_id(std::uint32_t slot) const override { return figures_.id(slot); }
	void hold(bool held) override;
	void tick(std::int64_t now_usec) override { figures_.tick(now_usec); }
	void read(std::span<double> values, std::int64_t /*now_usec*/) override { figures_.read(values); }
	/// The last verdict of the "Bound by" feed its figures hold (a rule that reads `bound_by.<cause>`), or empty where
	/// they hold none or it has not judged yet.
	godot::String verdict() const override;
	const GubbinsSampler *sampler() const override { return figures_.probes_held().sampler(); }
	/// The places that the feeds of the figures `ids` name, each feed once.
	godot::PackedStringArray places(const godot::PackedStringArray &ids) const override;

private:
	WindowedFigures figures_;
};

} // namespace gubbins
