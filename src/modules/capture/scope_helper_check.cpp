// The native helper, as another extension builds it: its `Scope` calls the bound methods through the engine. Built into
// the library so the helper is compiled with it, and its resolution is checked on the engine it runs on
// (`GubbinsScope.is_native_helper_bound`).
#include "gubbins_scope.hpp"

namespace gubbins::capture {

bool native_helper_bound() {
	return ScopeMethods::get().bound();
}

} // namespace gubbins::capture
