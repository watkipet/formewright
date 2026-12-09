// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <string>
#include <vector>

// Run a configured executable with an argument vector. Inherit diagnostic streams.
void run_process(const std::vector<std::string>& command);
