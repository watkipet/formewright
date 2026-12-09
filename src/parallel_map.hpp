// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <peachpup/blocks.hpp>

namespace formewright {

// Collect each result in the map's declared instance order.
std::vector<std::string> mapped_text(peachpup::runtime::BlockPtr batch,
                                     const peachpup::runtime::Signals& inputs);

} // namespace formewright
