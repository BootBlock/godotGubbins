#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/figures/figure_family.h"
#include "core/gubbins_source.h"
#include "modules/counters/logic/counter_reading.h"

namespace gubbins::counters {

/// The counters module's family in the figure catalogue: `counter.<id>`, a counter of the process or the machine
/// (`counter.process_cpu`, `counter.video_memory_used`), each read once a second on the counters' worker thread, and
/// only while a reader holds it (`CounterFeed`). A counter that has no value reads NAN ("unknown" to a rule), and
/// `GubbinsCounters` says why.
class CounterFamily : public FigureFamily {
public:
	/// The root of its ids, reserved for the counters module in `MODULE_FIGURE_FAMILIES`.
	static constexpr std::string_view ROOT = "counter";

	std::string_view root() const override { return ROOT; }
	std::optional<Figure> resolve(std::string_view id, const GubbinsHost &host) const override;
	void list_ids(godot::PackedStringArray &ids) const override;
	FamilyNeeds needs() const override { return {}; }
	std::unique_ptr<FigureFeed> make_feed(const GubbinsHost &host) const override;
};

/// The one counter family the counters module registers.
const CounterFamily &counter_family();

/// Appends the id of every counter, `counter.<member>`, in the order of `CounterId`, to `ids`.
void append_counter_ids(godot::PackedStringArray &ids);
/// The counter `id` names, or nothing for an id that is not a counter's.
std::optional<CounterId> counter_of(std::string_view id);

/// The counter figures of one reader: it holds the counters its reader declared while its reader holds it, and its
/// sample claims the shared reader's reading and asks for the next.
class CounterFeed : public FigureFeed {
public:
	explicit CounterFeed(const CounterFamily &family) : FigureFeed(family) {}
	~CounterFeed() override;

	const std::vector<godot::Ref<GubbinsSource>> &sources() const override { return sources_; }
	void restart() override {}
	void declare(const Figure &figure) override;
	void set_held(bool held) override;
	void sample(std::int64_t now_usec, const FigureContext &context, const GubbinsHost &host) override;

	/// The counter's value; NAN while it has none or the feed is not held.
	double value(const Figure &figure) const override;
	/// Empty: a counter is a value, never a text.
	const godot::String &text(const Figure & /*figure*/) const override { return text_; }
	double text_band_value(const Figure &figure) const override;

private:
	/// None: its figures read the counters' reader, never a source.
	std::vector<godot::Ref<GubbinsSource>> sources_;
	godot::String text_;
	/// The counters its reader declared.
	CounterMask declared_ = 0;
	bool held_ = false;
};

} // namespace gubbins::counters
