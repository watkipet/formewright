// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <filesystem>
#include <peachpup/blocks.hpp>

enum class MarkdownReader { pandoc, peachpup };

peachpup::runtime::BlockPtr markdown_file_block(const std::filesystem::path& output,
                                               MarkdownReader reader);
peachpup::runtime::BlockPtr markdown_draft_file_block();
peachpup::runtime::BlockPtr publishing_graph(const std::filesystem::path& work,
                                           MarkdownReader reader = MarkdownReader::pandoc);
