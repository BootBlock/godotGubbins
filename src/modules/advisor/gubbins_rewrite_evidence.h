#pragma once

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "modules/advisor/gubbins_advice.h"
#include "modules/diagnose/gubbins_finding.h"
#include "modules/guide/gubbins_evidence.h"

namespace gubbins {

/// The evidence of a rewrite prompt: a finding's, with the advice on its hot path, that path's source lines, and the
/// public API of its script, which a rewrite keeps. A bundle writes the advice and the API with the rest.
///
/// `gather_rewrite` reads it all from the running game; a test or a tool sets every field itself.
class GubbinsRewriteEvidence : public GubbinsEvidence {
	GDCLASS(GubbinsRewriteEvidence, GubbinsEvidence)

protected:
	static void _bind_methods();

public:
	/// The evidence of `finding` in the running game, with `advice` on its hot path.
	static godot::Ref<GubbinsRewriteEvidence> gather_rewrite(
			const godot::Ref<GubbinsFinding> &finding, const godot::Ref<GubbinsAdvice> &advice);

	void set_advice(const godot::Ref<GubbinsAdvice> &advice) { advice_ = advice; }
	godot::Ref<GubbinsAdvice> get_advice() const { return advice_; }
	/// The source of the hot path's lines, as the script writes them.
	void set_source_lines(const godot::String &source) { source_lines_ = source; }
	godot::String get_source_lines() const { return source_lines_; }
	/// The script's signals, methods and exported properties, one a line, each as GDScript declares it. A name that
	/// starts with `_` is private, and left out. To set it says that it is known, an empty one too.
	void set_public_api(const godot::PackedStringArray &api) {
		public_api_ = api;
		public_api_known_ = true;
	}
	godot::PackedStringArray get_public_api() const { return public_api_; }
	/// Native: whether the public API is known, so that an empty one says that there is none.
	bool is_public_api_known() const { return public_api_known_; }

	/// The public API of `script`, as `get_public_api` lists it.
	static godot::PackedStringArray api_of(const godot::Ref<godot::Script> &script);

	godot::Dictionary to_dictionary() const override;

private:
	godot::Ref<GubbinsAdvice> advice_;
	godot::String source_lines_;
	godot::PackedStringArray public_api_;
	bool public_api_known_ = false;
};

} // namespace gubbins
