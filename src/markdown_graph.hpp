// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <peachpup/blocks.hpp>

namespace formewright::markdown {

// Input "source" is UTF-8 Markdown text. Outputs are "xml" and the structured body "draft".
peachpup::runtime::BlockPtr ast_graph();
peachpup::runtime::BlockPtr metadata_block();

// Fragments expose "xml". Concatenation follows child declaration order.
peachpup::runtime::BlockPtr xml_group(std::string name, std::vector<peachpup::runtime::Child> fragments,
                                      std::string prefix, std::string suffix);

} // namespace formewright::markdown
