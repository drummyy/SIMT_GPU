#pragma once

#include <ostream>
#include <string>
#include <vector>

namespace tinysimt {

// Exit codes of tinysimt_iss.
inline constexpr int kExitDone = 0;      // DONE without ERROR
inline constexpr int kExitError = 1;     // DONE with ERROR (fault, BAD_LAUNCH)
inline constexpr int kExitUsage = 2;     // usage or I/O error
inline constexpr int kExitStepLimit = 3; // --max-steps reached, not DONE

// The tinysimt_iss command-line driver; args excludes the program name.
int run_cli(const std::vector<std::string> &args, std::ostream &out,
            std::ostream &err);

} // namespace tinysimt
