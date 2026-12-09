// SPDX-License-Identifier: Apache-2.0
#include "agent_batch.hpp"

#include <algorithm>
#include <thread>

namespace formewright {
using namespace peachpup::runtime;

BlockPtr agent_batch(std::string collection, std::string agent, BlockFactory factory) {
    constexpr unsigned worker_limit = 4;
    const auto workers = std::clamp(std::thread::hardware_concurrency(), 1u, worker_limit);
    auto collect = Block::collection(collection);
    return Block::composite(std::move(collection),
        {{{"items", Type::collection}}, {{"graph", Type::block}, {"results", Type::collection}}},
        {{{"agent", Block::agent(std::move(agent), std::move(factory))},
          {"collection", std::move(collect)},
          {"execute", Block::execute_collection("Run the work blocks", workers)}},
         {{{"", "items"}, {"agent", "items"}},
          {{"agent", "blocks"}, {"collection", "blocks"}},
          {{"collection", "graph"}, {"execute", "graph"}},
          {{"collection", "graph"}, {"", "graph"}},
          {{"execute", "results"}, {"", "results"}}}});
}

std::vector<std::string> collected_text(const Collection& results) {
    std::vector<std::string> values;
    values.reserve(results.elements.size());
    std::string errors;
    for (const auto& entry : results.elements) {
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
