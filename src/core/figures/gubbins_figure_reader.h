#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/figures/live_figures.h"

namespace gubbins {

/// Reads live figures for a script, by the ids that Redline, the rules and the benchmark use (`frame.mean`, `gpu`,
/// `scope.<name>`). It measures only between `acquire` and `release`, and then costs what a panel with the same figures
/// does. Without that it does nothing.
class GubbinsFigureReader : public godot::RefCounted {
	GDCLASS(GubbinsFigureReader, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	GubbinsFigureReader() = default;
	~GubbinsFigureReader() override;

	/// Every id that names a figure now.
	static godot::PackedStringArray get_known_ids();

	/// The figures to read, and the ids among them that name none, which it leaves out. A held reader goes on with the new ones.
	godot::PackedStringArray set_ids(const godot::PackedStringArray &ids);
	godot::PackedStringArray get_ids() const;

	/// Begins to measure. False, with nothing held, where it has no figure or the game has no scene tree.
	bool acquire();
	void release();
	bool is_held() const { return is_called_; }

	/// The newest value of `id`, over the last quarter of a second, or NAN for one that is not measured or not read here.
	double get_value(const godot::String &id) const;
	/// What `id` read in the last `seconds` (at most 10): `samples`, `seconds`, `is_every_frame`, and where the samples can
	/// tell them, `middle`, `worst` and `worst_share` (what the worst 1 % reach). Empty for a figure that is not read here.
	godot::Dictionary get_summary(const godot::String &id, double seconds) const;

private:
	struct Read {
		godot::String id;
		std::uint32_t slot = 0;
	};

	void on_frame();
	void let_go();
	std::optional<std::uint32_t> slot_of(const godot::String &id) const;

	LiveFigures figures_;
	godot::PackedStringArray ids_;
	/// The figures that it has while it is held.
	std::vector<Read> reads_;
	godot::ObjectID tree_id_;
	bool is_called_ = false;
};

} // namespace gubbins
