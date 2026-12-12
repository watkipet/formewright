// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <peachpup/blocks.hpp>

namespace formewright {

// Input "items"; outputs "graph" for inspection and ordered "results" after execution.
peachpup::runtime::BlockPtr agent_batch(std::string collection, std::string agent,
                                       peachpup::runtime::BlockFactory factory);
// A work block exposes its bound parameters as an ordinary child and reuses the operation.
peachpup::runtime::BlockPtr work_template(std::string name, std::string type,
    peachpup::runtime::BlockPtr operation, std::vector<peachpup::runtime::Element> defaults);
peachpup::runtime::BlockPtr bind_work(const peachpup::runtime::BlockPtr& prototype,
                                     const peachpup::runtime::Signals& properties);
peachpup::runtime::BlockPtr instantiate(const peachpup::runtime::BlockPtr& factory,
    const peachpup::runtime::Signals& properties, const peachpup::runtime::ExecutionContext& execution);
std::vector<std::string> collected_text(peachpup::runtime::BlockPtr results);

} // namespace formewright
