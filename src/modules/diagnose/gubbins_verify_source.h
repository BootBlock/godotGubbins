#pragma once

#include <cstdint>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>

namespace gubbins {

/// Where a diagnosis finds the verify clause of each rule's guidance: what holds once a finding's cause is fixed. The
/// guide module's guidebook (`GubbinsGuidebook`) is one, installed for every diagnosis while that module runs; a test
/// gives a diagnosis one of its own (`GubbinsDiagnosis.verify_source`). Diagnose names no guidance itself, so it is
/// built and runs without the guide module, and then verifies nothing.
class GubbinsVerifySource : public godot::RefCounted {
	GDCLASS(GubbinsVerifySource, godot::RefCounted)

protected:
	static void _bind_methods() {}

public:
	/// A guidance's verify clause, as a source answers for its id.
	struct Clause {
		/// Whether a guidance of that id exists.
		bool known = false;
		/// Its clause, or empty for none.
		godot::String text;
	};

	/// Whether it gives clauses now (false while its module is off): a diagnosis asks nothing of one that does not.
	virtual bool serves() const { return false; }
	/// The verify clause of the guidance `guidance_id`.
	virtual Clause verify_clause(const godot::StringName & /*guidance_id*/) { return Clause{}; }
	/// A number that moves whenever its clauses may have changed, so a diagnosis compiles them again only then.
	virtual int64_t get_revision() const { return 0; }

	/// Makes `source` the one every diagnosis without its own asks (null for none); the guide module installs its
	/// shared guidebook as it starts.
	static void install(const godot::Ref<GubbinsVerifySource> &source);
	static godot::Ref<GubbinsVerifySource> get_installed() { return installed_; }

private:
	static godot::Ref<GubbinsVerifySource> installed_;
};

} // namespace gubbins
