// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <filesystem>
#include <peachpup/blocks.hpp>

peachpup::runtime::BlockPtr publishing_graph(const std::filesystem::path& work);
