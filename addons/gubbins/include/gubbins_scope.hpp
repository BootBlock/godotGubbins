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
/// A scope may say what it works on, for the figures `scope.<name>.unseen`, `.unchanged`, `.elements` and `.scaling`:
///
///     gubbins::Scope scope(THINK, this);            // the object it works for
///     scope.elements(neighbours.size());            // how many elements it works on
///     scope.result(static_cast<int64_t>(chosen));   // a hash of what it came to
///
/// The bound static methods of `GubbinsScope` it calls (`begin`, `begin_for`, `elements`, `end`, `end_with_hash`) are
/// resolved once, on the first scope, through godot-cpp's ClassDB method binds, and called with no `Variant`. Where godotGubbins is not loaded, or was
/// built without its capture module, a warning is printed once and every scope does nothing. While nothing records
/// them, a scope costs its calls into the engine and one branch in each.

#include <cstdint>

#include <gdextension_interface.h>

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/string_name.hpp>

namespace gubbins {

/// The methods of `GubbinsScope` as the engine binds them, resolved once: what a `Scope` calls.
class ScopeMethods {
public:
	/// The hashes of the methods' signatures, by which the engine finds their binds: `begin(name: StringName) -> void`,
	/// `begin_for(name: StringName, subject: Object) -> void`, `elements(count: int) -> void`, `end() -> void` and
	/// `end_with_hash(result_hash: int) -> void`.
	static constexpr GDExtensionInt BEGIN_HASH = 3304788590;
	static constexpr GDExtensionInt BEGIN_FOR_HASH = 965313290;
	static constexpr GDExtensionInt ELEMENTS_HASH = 1286410249;
	static constexpr GDExtensionInt END_HASH = 3218959716;
	static constexpr GDExtensionInt END_WITH_HASH_HASH = 1286410249;

	/// The methods, resolved on the first call (after every extension has registered its classes).
	static const ScopeMethods &get() {
		static const ScopeMethods methods;
		return methods;
	}

	/// Whether every method was found: false where godotGubbins is not loaded, has no capture module or is of another
	/// version. Then every call does nothing, so a begin never goes without its end.
	bool bound() const { return bound_; }

	void begin(const godot::StringName &name) const {
		if (bound_) {
			const GDExtensionConstTypePtr arguments[1] = { &name };
			::godot::gdextension_interface::object_method_bind_ptrcall(begin_, nullptr, arguments, nullptr);
		}
	}

	void begin_for(const godot::StringName &name, const godot::Object *subject) const {
		if (bound_) {
			const void *const object = subject != nullptr ? subject->_owner : nullptr;
			const GDExtensionConstTypePtr arguments[2] = { &name, &object };
			::godot::gdextension_interface::object_method_bind_ptrcall(begin_for_, nullptr, arguments, nullptr);
		}
	}

	void elements(int64_t count) const { call_with(elements_, count); }

	void end() const {
		if (bound_) {
			::godot::gdextension_interface::object_method_bind_ptrcall(end_, nullptr, nullptr, nullptr);
		}
	}

	void end_with_hash(int64_t result_hash) const { call_with(end_with_hash_, result_hash); }

private:
	ScopeMethods() {
		begin_ = method("begin", BEGIN_HASH);
		begin_for_ = method("begin_for", BEGIN_FOR_HASH);
		elements_ = method("elements", ELEMENTS_HASH);
		end_ = method("end", END_HASH);
		end_with_hash_ = method("end_with_hash", END_WITH_HASH_HASH);
		bound_ = begin_ != nullptr && begin_for_ != nullptr && elements_ != nullptr && end_ != nullptr &&
				end_with_hash_ != nullptr;
		if (!bound_) {
			WARN_PRINT("godotGubbins cost scopes: GubbinsScope is not loaded (no godotGubbins, or one built without its "
					   "capture module, or of another version); native scopes record nothing.");
		}
	}

	static GDExtensionMethodBindPtr method(const char *name, GDExtensionInt hash) {
		const godot::StringName class_name("GubbinsScope");
		const godot::StringName method_name(name);
		return ::godot::gdextension_interface::classdb_get_method_bind(
				class_name._native_ptr(), method_name._native_ptr(), hash);
	}

	void call_with(GDExtensionMethodBindPtr bind, int64_t value) const {
		if (bound_) {
			const GDExtensionConstTypePtr arguments[1] = { &value };
			::godot::gdextension_interface::object_method_bind_ptrcall(bind, nullptr, arguments, nullptr);
		}
	}

	GDExtensionMethodBindPtr begin_ = nullptr;
	GDExtensionMethodBindPtr begin_for_ = nullptr;
	GDExtensionMethodBindPtr elements_ = nullptr;
	GDExtensionMethodBindPtr end_ = nullptr;
	GDExtensionMethodBindPtr end_with_hash_ = nullptr;
	bool bound_ = false;
};

/// A cost scope that lasts as long as it does: begun as it is made, ended as it goes. Scopes nest, on any thread; one
/// thread's scopes end in the reverse order they began.
class Scope {
public:
	explicit Scope(const godot::StringName &name) { begin(name); }
	/// A scope that works for the object `subject` (null for none), a pointer to a live object.
	Scope(const godot::StringName &name, const godot::Object *subject) { begin_for(name, subject); }
	~Scope() {
		if (has_result_) {
			end_with_hash(result_hash_);
		} else {
			end();
		}
	}
	Scope(const Scope &) = delete;
	Scope &operator=(const Scope &) = delete;

	/// Notes what the scope came to, by a hash of it, given to `GubbinsScope.end_with_hash` as the scope ends.
	void result(int64_t result_hash) {
		result_hash_ = result_hash;
		has_result_ = true;
	}

	/// Opens the scope `name` on the calling thread, for a block a `Scope` cannot span.
	static void begin(const godot::StringName &name) { ScopeMethods::get().begin(name); }

	/// Opens the scope `name` on the calling thread, working for the object `subject` (null for none).
	static void begin_for(const godot::StringName &name, const godot::Object *subject) {
		ScopeMethods::get().begin_for(name, subject);
	}

	/// Notes that the innermost scope open on the calling thread works on `count` elements.
	static void elements(int64_t count) { ScopeMethods::get().elements(count); }

	/// Closes the innermost scope open on the calling thread.
	static void end() { ScopeMethods::get().end(); }

	/// Closes the innermost scope open on the calling thread, noting what it came to by a hash of it.
	static void end_with_hash(int64_t result_hash) { ScopeMethods::get().end_with_hash(result_hash); }

private:
	int64_t result_hash_ = 0;
	bool has_result_ = false;
};

} // namespace gubbins
