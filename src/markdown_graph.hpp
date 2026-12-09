// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <peachpup/blocks.hpp>

namespace formewright::markdown {

// Input "source" is UTF-8 Markdown text. Output "xml" is a complete Pandoc XML AST.
peachpup::runtime::BlockPtr ast_graph();

} // namespace formewright::markdown
