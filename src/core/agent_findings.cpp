#include "core/agent_findings.h"

namespace gubbins {

namespace {

AgentFindingsSource *registered = nullptr;

} // namespace

void set_agent_findings_source(AgentFindingsSource *source) {
	registered = source;
}

AgentFindingsSource *agent_findings_source() {
	return registered;
}

} // namespace gubbins
