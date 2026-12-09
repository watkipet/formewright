// SPDX-License-Identifier: Apache-2.0
#include "agent_batch.hpp"

#include <algorithm>
#include <thread>

namespace formewright {
using namespace peachpup::runtime;

BlockPtr agent_batch(std::string collection, std::string agent, BlockFactory factory) {
    constexpr unsigned worker_limit = 4;
    const auto workers = std::clamp(std::thread::hardware_concurrency(), 1u, worker_limit);
    auto create = Block::agent(std::move(agent), collection, std::move(factory));
    return Block::composite(std::move(collection),
        {{{"items", Type::block}}, {{"graph", Type::block}, {"results", Type::block}}},
        {{{"agent", std::move(create)},
          {"execute", Block::execute_collection("Run the work blocks", workers)}},
         {{{"", "items"}, {"agent", "items"}},
          {{"agent", "graph"}, {"execute", "graph"}},
          {{"agent", "graph"}, {"", "graph"}},
          {{"execute", "results"}, {"", "results"}}}});
}

std::vector<std::string> collected_text(BlockPtr block) {
    const auto results = read_values(std::move(block));
    std::vector<std::string> values;
    values.reserve(results.size());
    std::string errors;
    for (const auto& entry : results) {
        if (const auto* failure = std::get_if<Failure>(&entry.signal)) {
            errors += "\n" + entry.name + ": " + failure->message;
        } else {
            values.push_back(std::get<std::string>(std::get<Value>(entry.signal)));
        }
    }
    if (!errors.empty()) {
        throw std::runtime_error("work blocks failed:" + errors);
    }
    return values;
}
} // namespace formewright
