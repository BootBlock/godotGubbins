// The native helper as another extension builds it: without GUBBINS_LIBRARY, so its `Scope` calls the bound methods
// through the engine. Built into the library so the helper is compiled with it, and its resolution is checked on the
// engine it runs on (`GubbinsScope.is_native_helper_bound`).
#undef GUBBINS_LIBRARY
#include "gubbins_scope.hpp"

namespace gubbins::capture {

bool native_helper_bound() {
	return ScopeMethods::get().bound();
}

} // namespace gubbins::capture
