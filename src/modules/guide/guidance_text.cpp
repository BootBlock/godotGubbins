#include "modules/guide/guidance_text.h"

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "core/gubbins_host.h"

namespace gubbins {

namespace {

/// `lines` as `worded_list` writes them; "None given." for none.
godot::String marked_lines(const GubbinsHost &host, const godot::PackedStringArray &lines, bool numbered) {
	return lines.is_empty() ? host.translate(GUIDANCE_NONE) : worded_list(lines, numbered);
}

} // namespace

godot::String worded_list(const godot::PackedStringArray &items, bool numbered) {
	godot::String out;
	for (int64_t index = 0; index < items.size(); ++index) {
		out += (numbered ? godot::String::num_int64(index + 1) + ". " : godot::String("- ")) + items[index] + "\n";
	}
	return out;
}

godot::PackedStringArray guidance_items(const GubbinsHost &host, const godot::PackedStringArray &items) {
	godot::PackedStringArray out;
	for (int64_t index = 0; index < items.size(); ++index) {
		out.push_back(host.translate(godot::StringName(items[index])));
	}
	return out;
}

godot::PackedStringArray guidance_fix_items(const GubbinsHost &host, const godot::TypedArray<GubbinsGuidanceFix> &fixes) {
	godot::PackedStringArray out;
	for (int64_t index = 0; index < fixes.size(); ++index) {
		const godot::Ref<GubbinsGuidanceFix> fix = fixes[index];
		if (fix.is_valid()) {
			out.push_back(host.translate(godot::StringName(fix->get_action())) + " " + host.translate("Trade-off:") +
					" " + host.translate(godot::StringName(fix->get_trade_off())));
		}
	}
	return out;
}

godot::String guidance_list(const GubbinsHost &host, const godot::PackedStringArray &items, bool numbered) {
	return marked_lines(host, guidance_items(host, items), numbered);
}

godot::String guidance_fixes(const GubbinsHost &host, const godot::TypedArray<GubbinsGuidanceFix> &fixes) {
	return marked_lines(host, guidance_fix_items(host, fixes), true);
}

godot::String guidance_verify(const GubbinsHost &host, const godot::String &verify, bool markdown) {
	const godot::String clause = verify.strip_edges();
	if (clause.is_empty()) {
		return host.translate("The fix is done when the finding is no longer raised.");
	}
	const godot::String intro = host.translate("Once the finding resolves, the suite marks it verified when this has "
											   "held for its sustain window (its own `for`, else the rule's):");
	if (markdown) {
		return intro + godot::String("\n\n```\n") + clause + godot::String("\n```\n");
	}
	return intro + godot::String("\n") + clause;
}

} // namespace gubbins
