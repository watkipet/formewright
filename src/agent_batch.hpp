// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <peachpup/blocks.hpp>

namespace formewright {

// Input "items"; outputs "graph" for inspection and ordered "results" after execution.
peachpup::runtime::BlockPtr agent_batch(std::string collection, std::string agent,
                                       peachpup::runtime::BlockFactory factory);
std::vector<std::string> collected_text(const peachpup::runtime::Collection& results);

} // namespace formewright
