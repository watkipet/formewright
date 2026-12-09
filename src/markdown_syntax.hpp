// SPDX-License-Identifier: Apache-2.0
#pragma once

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
using NestedParser = std::function<std::string(std::string_view, bool plain)>;

struct ParsedBlock {
    std::string xml;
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

std::optional<ParsedBlock> table(std::span<const std::string_view> lines,
                                 const References& references);
bool starts_list(std::string_view line);
std::optional<ParsedBlock> list(std::span<const std::string_view> lines,
                                const NestedParser& parse);

std::string normalize_source(std::string_view text);
std::pair<std::string_view, std::string_view> front_matter(std::string_view source);
std::string metadata_xml(std::string_view front_matter);
std::string body_xml(std::string_view source);

} // namespace formewright::markdown
