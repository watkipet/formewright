// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <filesystem>
#include <string_view>
#include <peachpup/blocks.hpp>

enum class MarkdownReader { pandoc, peachpup };

peachpup::runtime::BlockPtr publishing_node(std::string_view key, const std::filesystem::path& work);
