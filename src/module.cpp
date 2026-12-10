// SPDX-License-Identifier: Apache-2.0
#include "publishing.hpp"
#include <peachpup/extensions.hpp>

extern "C" PEACHPUP_EXPORT void peachpup_native_cpp_v3(
    const peachpup::runtime::NativeBinding* binding, peachpup::runtime::BlockPtr* block) {
    if (binding->version != 1) {
        return;
    }
    const auto path = std::filesystem::path(std::u8string(binding->configuration.begin(),
                                                         binding->configuration.end()));
    if (binding->key == "formewright.publication.peachpup") {
        *block = publishing_graph(path, MarkdownReader::peachpup);
    } else if (binding->key == "formewright.publication.pandoc") {
        *block = publishing_graph(path, MarkdownReader::pandoc);
    } else if (binding->key == "formewright.markdown.peachpup") {
        *block = markdown_file_block(path, MarkdownReader::peachpup);
    } else if (binding->key == "formewright.markdown.pandoc") {
        *block = markdown_file_block(path, MarkdownReader::pandoc);
    } else if (binding->key == "formewright.draft.peachpup") {
        *block = markdown_draft_file_block();
    }
}
