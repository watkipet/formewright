// SPDX-License-Identifier: Apache-2.0
#include "agent_batch.hpp"

namespace formewright {
using namespace peachpup::runtime;

BlockPtr agent_batch(std::string collection, std::string agent, BlockFactory factory) {
    auto create = Block::agent(std::move(agent), collection, std::move(factory));
    return Block::composite(std::move(collection),
        {{{"items", Type::block}}, {{"graph", Type::block}, {"results", Type::block}}},
        {{{"agent", std::move(create)},
          {"execute", Block::execute_collection("Run the work blocks")}},
         {{{"", "items"}, {"agent", "items"}},
          {{"agent", "graph"}, {"execute", "graph"}},
          {{"agent", "graph"}, {"", "graph"}},
          {{"execute", "results"}, {"", "results"}}}});
}

BlockPtr work_template(std::string name, std::string type, BlockPtr operation,
                       std::vector<Element> defaults) {
    auto parameters = Block::values("Work parameters", std::move(defaults));
    auto outputs = operation->contract.outputs;
    Graph graph{{{"parameters", parameters}, {"operation", std::move(operation)}}, {}};
    for (const auto& port : parameters->contract.outputs) {
        graph.connections.push_back({{"parameters", port.name}, {"operation", port.name}});
    }
    for (const auto& port : outputs) {
        graph.connections.push_back({{"operation", port.name}, {"", port.name}});
    }
    return Block::composite(std::move(name), {{}, std::move(outputs)}, std::move(graph))
        ->with_type(std::move(type));
}

BlockPtr bind_work(const BlockPtr& prototype, const Signals& properties) {
    return prototype->with_child("parameters", inspect(*prototype, {"parameters"}).with_values(properties));
}

BlockPtr instantiate(const BlockPtr& factory, const Signals& properties, const ExecutionContext& execution) {
    auto outputs = execution.evaluate(factory, properties, {"block"});
    auto& result = outputs.at("block");
    if (const auto* failure = std::get_if<Failure>(&result)) {
        throw std::runtime_error(failure->block + ": " + failure->message);
    }
    return std::get<BlockPtr>(std::get<Value>(std::move(result)));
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
