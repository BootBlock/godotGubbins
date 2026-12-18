#pragma once

/// godotGubbins cost scopes for native code (C++ on godot-cpp, Godot 4.8).
///
/// Add this folder (`addons/gubbins/include`) to the include path of a GDExtension built on godot-cpp, then time a
/// block with a scope that ends with it:
///
///     #include "gubbins_scope.hpp"
///
///     void Swarm::step() {
///         static const godot::StringName STEP("swarm.step");
///         const gubbins::Scope scope(STEP);
///         ...
///     }
///
/// It shows as `scope.swarm.step` on a Redline board, reads in a Diagnose trigger, and lands in a capture, as a scope
/// begun from GDScript or C# does (`GubbinsScope.begin`, `GubbinsScope.end`). Keep the name a static `StringName`: one
/// made each call costs more than the scope.
///
/// The two bound static methods `GubbinsScope.begin` and `GubbinsScope.end` are resolved once, on the first scope,
/// through godot-cpp's ClassDB method binds, and called with no `Variant`. Where godotGubbins is not loaded, or was
/// built without its capture module, a warning is printed once and every scope does nothing. While nothing records
/// them, a scope costs the two calls into the engine and one branch in each.
///
/// Inside godotGubbins (built with `GUBBINS_LIBRARY`), the same `Scope` calls the recording directly.

#include <gdextension_interface.h>

#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/string_name.hpp>

#if defined(GUBBINS_LIBRARY)
#include "modules/capture/scope_calls.h"
#endif

namespace gubbins {

/// `GubbinsScope.begin` and `GubbinsScope.end` as the engine binds them, resolved once: what a native caller outside
/// godotGubbins calls.
class ScopeMethods {
public:
	/// The hashes of the two methods' signatures (`begin(name: StringName) -> void`, `end() -> void`), by which the
	/// engine finds their binds.
	static constexpr GDExtensionInt BEGIN_HASH = 3304788590;
	static constexpr GDExtensionInt END_HASH = 3218959716;

	/// The methods, resolved on the first call (after every extension has registered its classes).
	static const ScopeMethods &get() {
		static const ScopeMethods methods;
		return methods;
	}

	/// Whether both methods were found: false where godotGubbins is not loaded or has no capture module.
	bool bound() const { return begin_ != nullptr && end_ != nullptr; }

	void begin(const godot::StringName &name) const {
		if (begin_ != nullptr) {
			const GDExtensionConstTypePtr arguments[1] = { &name };
			::godot::gdextension_interface::object_method_bind_ptrcall(begin_, nullptr, arguments, nullptr);
		}
	}

	void end() const {
		if (end_ != nullptr) {
			::godot::gdextension_interface::object_method_bind_ptrcall(end_, nullptr, nullptr, nullptr);
		}
	}

private:
	ScopeMethods() {
		const godot::StringName class_name("GubbinsScope");
		const godot::StringName begin_name("begin");
		const godot::StringName end_name("end");
		begin_ = ::godot::gdextension_interface::classdb_get_method_bind(
				class_name._native_ptr(), begin_name._native_ptr(), BEGIN_HASH);
		end_ = ::godot::gdextension_interface::classdb_get_method_bind(
				class_name._native_ptr(), end_name._native_ptr(), END_HASH);
		if (!bound()) {
			WARN_PRINT("godotGubbins cost scopes: GubbinsScope is not loaded (no godotGubbins, or one built without its "
					   "capture module, or of another version); native scopes record nothing.");
		}
	}

	GDExtensionMethodBindPtr begin_ = nullptr;
	GDExtensionMethodBindPtr end_ = nullptr;
};

#if defined(GUBBINS_LIBRARY)
inline namespace scope_inside {
#else
inline namespace scope_outside {
#endif

/// A cost scope that lasts as long as it does: begun as it is made, ended as it goes. Scopes nest, on any thread; one
/// thread's scopes end in the reverse order they began.
class Scope {
public:
	explicit Scope(const godot::StringName &name) { begin(name); }
	~Scope() { end(); }
	Scope(const Scope &) = delete;
	Scope &operator=(const Scope &) = delete;

	/// Opens the scope `name` on the calling thread, for a block a `Scope` cannot span.
	static void begin(const godot::StringName &name) {
#if defined(GUBBINS_LIBRARY)
		capture::begin_scope(name);
#else
		ScopeMethods::get().begin(name);
#endif
	}

	/// Closes the innermost scope open on the calling thread.
	static void end() {
#if defined(GUBBINS_LIBRARY)
		capture::end_scope();
#else
		ScopeMethods::get().end();
#endif
	}
};

} // namespace scope_inside or scope_outside

} // namespace gubbins
