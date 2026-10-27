#include "handoff_template.hpp"

namespace plainroot::agent_memory {

std::string handoff_template() {
  return R"(Project key:
Task:
Canonical worktree:
Branch and commit:
Worktree state and changed files:

Completed (verified):
-

Decisions and constraints:
-

Validation run (command and result):
-

Remaining gaps or risks:
-

Next action (one exact step, path, or command):
-

Source references:
-
)";
}

}  // namespace plainroot::agent_memory
