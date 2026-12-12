// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <peachpup/blocks.hpp>
#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace formewright::markdown {

struct Attributes {
    std::string id;
    std::vector<std::string> classes;
    std::vector<std::pair<std::string, std::string>> values;
};

struct LinkTarget {
    std::string source;
    std::string title;
    Attributes attributes;
};

struct Image {
    std::string label;
    std::string source;
    std::string title;
    Attributes attributes;
};

using References = std::map<std::string, LinkTarget, std::less<>>;
using NestedParser = std::function<peachpup::runtime::BlockPtr(std::string_view, bool plain)>;

struct DraftFactories {
    const peachpup::runtime::BlockPtr& definitions;
    const peachpup::runtime::ExecutionContext& execution;

    peachpup::runtime::BlockPtr make(const char* kind, const peachpup::runtime::Signals& properties) const;
};

struct ParsedBlock {
    peachpup::runtime::BlockPtr draft;
    std::size_t consumed;
};

std::string_view trim(std::string_view text);
std::string escape_text(std::string_view text);
std::string escape_attribute(std::string_view text);
std::optional<Attributes> parse_attributes(std::string_view text);
std::string attribute_xml(const Attributes& attributes);
std::string reference_key(std::string_view text);
std::vector<std::string_view> split_lines(std::string_view source);

std::optional<LinkTarget> link_target(std::string_view raw);
std::optional<Image> image(std::string_view text, const References& references = {});
std::string inline_xml(std::string_view text, const References& references = {});
std::string inline_text(std::string_view text, const References& references = {});

std::optional<ParsedBlock> table(std::span<const std::string_view> lines, const DraftFactories& factories);
std::string table_xml(const peachpup::runtime::BlockPtr& table, const References& references,
                      const peachpup::runtime::ExecutionContext& execution);
bool starts_list(std::string_view line);
std::optional<ParsedBlock> list(std::span<const std::string_view> lines,
                                const NestedParser& parse, const DraftFactories& factories);

std::string normalize_source(std::string_view text);
std::pair<std::string_view, std::string_view> front_matter(std::string_view source);

// Draft records and their ordered children travel through ordinary block ports.
using DraftFields = std::vector<peachpup::runtime::Element>;
const DraftFields& draft_fields(const peachpup::runtime::BlockPtr& record);
peachpup::runtime::BlockPtr draft_children(std::string name,
    std::vector<peachpup::runtime::BlockPtr> children);

template<class T>
const T& field(const peachpup::runtime::Signals& fields, const char* name) {
    return std::get<T>(std::get<peachpup::runtime::Value>(fields.at(name)));
}

template<class T>
const T& field(const DraftFields& fields, const char* name) {
    const auto entry = std::ranges::find(fields, name, &peachpup::runtime::Element::name);
    if (entry == fields.end()) {
        throw std::invalid_argument(std::string("missing Markdown draft field ") + name);
    }
    return std::get<T>(std::get<peachpup::runtime::Value>(entry->signal));
}

} // namespace formewright::markdown
