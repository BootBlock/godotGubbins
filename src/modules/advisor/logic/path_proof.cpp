#include "modules/advisor/logic/path_proof.h"

#include <utility>

namespace gubbins::advisor {

PathProof::PathProof(std::string source, LineRange lines) :
		source_(std::move(source)),
		text_(read_gdscript(source_)),
		types_(source_, text_),
		lines_(lines),
		proof_(check_kernel(text_, lines_, types_)) {}

std::string PathProof::copy() const {
	return proof_.lacks_types ? types_.copy() : std::string();
}

void PathProof::hear(std::span<const std::string> errors) {
	for (const std::string &error : errors) {
		types_.hear(error);
	}
	proof_ = check_kernel(text_, lines_, types_);
}

} // namespace gubbins::advisor
