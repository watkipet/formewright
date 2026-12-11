// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <peachpup/blocks.hpp>
#include <string_view>

namespace formewright::markdown {

peachpup::runtime::BlockPtr markdown_node(std::string_view key);
peachpup::runtime::BlockPtr metadata_node(std::string_view key);
peachpup::runtime::BlockPtr body_node(std::string_view key);

peachpup::runtime::BlockPtr xml_assembler(std::vector<peachpup::runtime::Port> inputs,
                                          std::string prefix, std::string suffix);
// Fragments expose "xml". Concatenation follows child declaration order.
peachpup::runtime::BlockPtr xml_group(std::string name, std::vector<peachpup::runtime::Child> fragments,
                                      std::string prefix, std::string suffix);

} // namespace formewright::markdown
