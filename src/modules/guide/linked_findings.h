#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/core/object_id.hpp>

#include "core/agent_findings.h"
#include "core/resource_packs.h"
#include "modules/diagnose/gubbins_diagnosis.h"
#include "modules/guide/finding_prompts.h"
#include "modules/guide/gubbins_rewrite_source.h"

namespace gubbins {

/// The agent's hold on the diagnosis. It joins the one that runs already, such as that of an open findings view, or
/// else starts the shared one, and lets go when its time is over. Neither end stops the other's use. While it holds
/// one, it looks at the clock once in each frame.
class LinkedFindings : public AgentFindingsSource {
public:
	LinkedFindings() = default;
	~LinkedFindings() override { let_go(); }
	LinkedFindings(const LinkedFindings &) = delete;
	LinkedFindings &operator=(const LinkedFindings &) = delete;

	/// The one that the module registers while it runs.
	static void start_shared();
	static void free_shared();

	bool prepare_start() override;
	void run_for(double seconds) override;
	void run_at_least(double seconds) override;
	void hold() override;
	void release() override;
	AgentFindings read() override;
	std::int64_t newest_number() const override { return GubbinsFinding::newest_number(); }
	AgentPrompt prompt(const std::string &which, AgentPromptKind kind) override;

private:
	static void on_shared_frame();
	void on_frame();
	void start();
	void let_go();
	/// Every finding known, in the order of `AgentFindings::findings`.
	std::vector<godot::Ref<GubbinsFinding>> known() const;
	AgentFinding described(const godot::Ref<GubbinsFinding> &finding, int64_t now_usec) const;

	static LinkedFindings *shared_;

	/// The diagnosis it holds, or held last, for its findings.
	godot::Ref<GubbinsDiagnosis> diagnosis_;
	/// What advises on the findings while it holds the diagnosis, or null.
	godot::Ref<GubbinsRewriteSource> rewrites_;
	std::optional<FindingPrompts> prompts_;
	/// The files of the rules and the guidance, while a start waits for them.
	std::optional<PacksAhead> ahead_;
	godot::ObjectID tree_id_;
	bool holds_ = false;
	int64_t until_usec_ = 0;
	/// The watches that need it.
	int32_t holders_ = 0;
	int64_t seen_usec_ = 0;
	int64_t paused_usec_ = 0;
	/// What the start took, until an answer told it.
	int64_t start_us_ = 0;
};

} // namespace gubbins
