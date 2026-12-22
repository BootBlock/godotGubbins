#pragma once

#include <span>
#include <string>

#include "modules/advisor/logic/gdscript_reader.h"
#include "modules/advisor/logic/kernel_check.h"
#include "modules/advisor/logic/static_read.h"
#include "modules/advisor/logic/type_probe.h"

namespace gubbins::advisor {

/// The proof of what kernel one hot path is (`check_kernel`), with the script's text that it is about.
///
/// It first says what it can without the types. Where only they are missing, `copy` is what the engine's analyser must
/// be asked, and `hear` takes the errors of that analysis and proves again.
class PathProof {
public:
	PathProof(std::string source, LineRange lines);
	PathProof(const PathProof &) = delete;
	PathProof &operator=(const PathProof &) = delete;

	/// The copy of the script that asks for the types, or an empty text where they could change nothing.
	std::string copy() const;
	void hear(std::span<const std::string> errors);

	const KernelProof &proof() const { return proof_; }
	/// Whether the engine's answers were heard, and were sure.
	bool knows_types() const { return types_.is_sure(); }

private:
	// Each is a view of the one before it.
	std::string source_;
	ScriptText text_;
	TypeProbe types_;
	LineRange lines_;
	KernelProof proof_;
};

} // namespace gubbins::advisor
