// SPDX-License-Identifier: Apache-2.0
#include "parallel_map.hpp"

#include <algorithm>
#include <thread>

namespace formewright {
using namespace peachpup::runtime;

std::vector<std::string> mapped_text(BlockPtr batch, const Signals& inputs) {
    constexpr unsigned worker_limit = 4;
    const auto workers = std::clamp(std::thread::hardware_concurrency(), 1u, worker_limit);
    const auto results = Runner(batch).read_parallel(inputs, workers);
    std::vector<std::string> values;
    values.reserve(results.size());
    std::string errors;
    for (const auto& port : batch->contract.outputs) {
        const Signal& signal = results.at(port.name);
        if (const auto* failure = std::get_if<Failure>(&signal)) {
            errors += "\n" + failure->block + ": " + failure->message;
        } else {
            values.push_back(std::get<std::string>(std::get<Value>(signal)));
        }
    }
    if (!errors.empty()) {
        throw std::runtime_error(batch->name + errors);
    }
    return values;
}
} // namespace formewright
