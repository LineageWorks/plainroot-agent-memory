#include "handoff_template.hpp"

#include <iostream>
#include <stdexcept>

using plainroot::agent_memory::handoff_template;

int main() {
  try {
    const auto content = handoff_template();
    for (const auto field : {
             "Project key:",
             "Canonical worktree:",
             "Branch and commit:",
             "Worktree state and changed files:",
             "Completed (verified):",
             "Decisions and constraints:",
             "Validation run (command and result):",
             "Remaining gaps or risks:",
             "Next action (one exact step, path, or command):",
             "Source references:",
         }) {
      if (content.find(field) == std::string::npos)
        throw std::runtime_error("handoff template is missing a required field");
    }
    std::cout << "handoff template: ok\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "handoff template test failed: " << error.what() << '\n';
    return 1;
  }
}
