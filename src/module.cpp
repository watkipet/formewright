// SPDX-License-Identifier: Apache-2.0
#include "publishing.hpp"
#include "markdown_graph.hpp"
#include <peachpup/extensions.hpp>

extern "C" PEACHPUP_EXPORT void peachpup_native_cpp_v3(
    const peachpup::runtime::NativeBinding* binding, peachpup::runtime::BlockPtr* block) {
    constexpr std::string_view prefix = "formewright.";
    if (binding->version != 1 || !binding->key.starts_with(prefix)) {
        return;
    }
    const std::string_view key = std::string_view(binding->key).substr(prefix.size());
    if (auto node = formewright::markdown::markdown_node(key)) {
        *block = std::move(node);
        return;
    }
    const auto path = std::filesystem::path(std::u8string(binding->configuration.begin(),
                                                         binding->configuration.end()));
    *block = publishing_node(key, path);
}
