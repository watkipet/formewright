// SPDX-License-Identifier: Apache-2.0
#include "markdown_syntax.hpp"
#include "agent_batch.hpp"
#include "markdown_graph.hpp"

#include <algorithm>
#include <set>
#include <stdexcept>

namespace formewright::markdown {
using namespace peachpup::runtime;
namespace {

std::runtime_error metadata_error(std::string_view message, std::size_t line) {
    return std::runtime_error("Markdown front matter, line " + std::to_string(line + 2) +
                              ": " + std::string(message));
}

std::string scalar_text(std::string_view source, std::size_t line) {
    if (!source.starts_with('"') && !source.starts_with('\'')) {
        std::size_t comment = source.find(" #");
        return std::string(trim(source.substr(0, comment)));
    }
    const char quote = source.front();
    std::string value;
    for (std::size_t pos = 1; pos < source.size(); ++pos) {
        char c = source[pos];
        if (c == quote) {
            if (quote == '\'' && pos + 1 < source.size() && source[pos + 1] == quote) {
                value += quote;
                ++pos;
                continue;
            }
            auto rest = trim(source.substr(pos + 1));
            if (!rest.empty() && !rest.starts_with('#')) {
                throw metadata_error("unexpected text after quoted value", line);
            }
            return value;
        }
        if (quote == '"' && c == '\\' && pos + 1 < source.size()) {
            c = source[++pos];
            if (c == 'n') {
                c = '\n';
            } else if (c == 't') {
                c = '\t';
            } else if (c != '"' && c != '\\' && c != '/') {
                throw metadata_error("unsupported escape in quoted value", line);
            }
        }
        value += c;
    }
    throw metadata_error("unclosed quoted value", line);
}

std::size_t key_end(std::string_view line) {
    if (!line.starts_with('"') && !line.starts_with('\'')) {
        return line.find(':');
    }
    const auto quote = line.front();
    for (std::size_t i = 1; i < line.size(); ++i) {
        if (quote == '"' && line[i] == '\\' && i + 1 < line.size()) {
            ++i;
        } else if (line[i] == quote) {
            if (quote == '\'' && i + 1 < line.size() && line[i + 1] == quote) {
                ++i;
                continue;
            }
            auto sep = line.find_first_not_of(" \t", i + 1);
            return sep != line.npos && line[sep] == ':' ? sep : line.npos;
        }
    }
    return line.npos;
}

std::string scalar(std::string_view source, std::size_t line) {
    if (source.starts_with('{') || source.starts_with('[') || source.starts_with('>') ||
        source.starts_with('|') || source.starts_with('&') || source.starts_with('*') ||
        source.starts_with('!')) {
        throw metadata_error("expected a scalar value; quote Markdown starting with punctuation", line);
    }
    const auto value = scalar_text(source, line);
    if (!source.starts_with('"') && !source.starts_with('\'')) {
        const auto key = reference_key(value);
        if (key.empty() || key == "null" || key == "~" || key.starts_with('#')) {
            return "<MetaString></MetaString>";
        }
        if (key == "true" || key == "yes" || key == "on") {
            return "<MetaBool value=\"true\" />";
        }
        if (key == "false" || key == "no" || key == "off") {
            return "<MetaBool value=\"false\" />";
        }
    }
    return "<MetaInlines>" + inline_xml(value) + "</MetaInlines>";
}

std::vector<std::string_view> flow_items(std::string_view source, std::size_t line) {
    if (!source.ends_with(']')) {
        throw metadata_error("unclosed inline metadata list", line);
    }
    source = trim(source.substr(1, source.size() - 2));
    std::vector<std::string_view> items;
    char quote = 0;
    std::size_t start = 0;
    for (std::size_t i = 0; i < source.size(); ++i) {
        const char c = source[i];
        if (quote == 0 && (c == '"' || c == '\'') && trim(source.substr(start, i - start)).empty()) {
            quote = c;
        } else if (c == quote) {
            if (c == '\'' && i + 1 < source.size() && source[i + 1] == c) {
                ++i;
            } else {
                quote = 0;
            }
        } else if (quote == '"' && c == '\\' && i + 1 < source.size()) {
            ++i;
        } else if (quote == 0 && c == ',') {
            items.push_back(trim(source.substr(start, i - start)));
            start = i + 1;
        }
    }
    if (start < source.size()) {
        items.push_back(trim(source.substr(start)));
    }
    return items;
}

} // namespace

std::pair<std::string_view, std::string_view> front_matter(std::string_view source) {
    if (!source.starts_with("---\n")) {
        return {{}, source};
    }
    auto after = source.substr(4);
    const auto lines = split_lines(after);
    const auto first = std::ranges::find_if(lines, [](std::string_view line) {
        return !trim(line).empty() && !trim(line).starts_with('#');
    });
    if (first == lines.end() ||
        (*first != "---" && *first != "..." && first->find(':') == std::string_view::npos)) {
        // An opening ruler followed by normal prose remains a Markdown ruler.
        return {{}, source};
    }
    const auto end = std::find_if(first, lines.end(), [](std::string_view line) {
        return line == "---" || line == "...";
    });
    if (end == lines.end()) {
        throw std::runtime_error("Markdown front matter is missing its closing delimiter");
    }
    const auto start = static_cast<std::size_t>(end->data() - after.data());
    const auto body = start + end->size();
    return {after.substr(0, start), after.substr(body < after.size() ? body + 1 : body)};
}

namespace {

BlockPtr allocate_metadata(std::string_view source, const BlockPtr& factory, const ExecutionContext& execution) {
    std::vector<Child> entries;
    std::set<std::string, std::less<>> keys;
    const auto lines = split_lines(source);
    auto make_scalar = [&](std::string_view value, std::size_t line) {
        return instantiate(factory, {{"source", Value{std::string(value)}},
                                     {"line", Value{static_cast<std::int64_t>(line)}}}, execution);
    };
    for (std::size_t i = 0; i < lines.size();) {
        const auto line = lines[i];
        const auto pos = i++;
        if (trim(line).empty() || trim(line).starts_with('#')) {
            continue;
        }
        const auto colon = key_end(line);
        if (colon == std::string_view::npos || line.starts_with(' ') || line.starts_with('\t')) {
            throw metadata_error("expected a top-level name and value", pos);
        }
        auto key = scalar_text(trim(line.substr(0, colon)), pos);
        if (key.empty()) {
            throw metadata_error("empty metadata name", pos);
        }
        auto value = trim(line.substr(colon + 1));
        std::vector<Child> items;
        auto add_item = [&](std::string_view item, std::size_t line_number) {
            items.push_back({"item-" + std::to_string(items.size() + 1), make_scalar(item, line_number)});
        };
        BlockPtr entry;
        if (value.empty() && i < lines.size() && trim(lines[i]).starts_with("- ")) {
            while (i < lines.size() && trim(lines[i]).starts_with("- ")) {
                add_item(trim(trim(lines[i]).substr(2)), i);
                ++i;
            }
            entry = xml_group("Convert metadata list", std::move(items), "<MetaList>", "</MetaList>");
        } else if (value.starts_with('[')) {
            for (auto item : flow_items(value, pos)) {
                add_item(item, pos);
            }
            entry = xml_group("Convert metadata list", std::move(items), "<MetaList>", "</MetaList>");
        } else {
            entry = make_scalar(value, pos);
        }
        if (!keys.insert(key).second) {
            throw metadata_error("duplicate name " + key, pos);
        }
        entries.push_back({std::move(key), std::move(entry)});
    }
    return Block::collection("Markdown metadata fields", std::move(entries));
}

} // namespace

BlockPtr metadata_node(std::string_view key) {
    if (key == "markdown.metadata.allocate") {
        return Block::primitive("Scan YAML and allocate field blocks",
            {{{"source", Type::text}, {"factory", Type::block}}, {{"fields", Type::block}}},
            [](const Signals& in, const ExecutionContext& execution) {
                const auto& source = std::get<std::string>(std::get<Value>(in.at("source")));
                const auto& factory = std::get<BlockPtr>(std::get<Value>(in.at("factory")));
                return Signals{{"fields", Value{allocate_metadata(source, factory, execution)}}};
            });
    }
    if (key == "markdown.metadata.scalar") {
        return Block::primitive("Render a metadata value",
            {{{"source", Type::text}, {"line", Type::integer}}, {{"xml", Type::text}}},
            [](const Signals& in) {
                return Signals{{"xml", Value{scalar(field<std::string>(in, "source"),
                    static_cast<std::size_t>(field<std::int64_t>(in, "line")))}}};
            });
    }
    if (key == "markdown.metadata.assemble") {
        return Block::primitive("Assemble metadata entries in key order",
            {{{"results", Type::block}}, {{"entries", Type::text}}}, [](const Signals& in) {
                auto results = read_values(std::get<BlockPtr>(std::get<Value>(in.at("results"))));
                for (const auto& entry : results) {
                    if (const auto* failure = std::get_if<Failure>(&entry.signal)) {
                        const auto* detail = failure;
                        while (!detail->causes.empty()) {
                            detail = &detail->causes.front();
                        }
                        throw std::runtime_error(detail->message);
                    }
                }
                std::ranges::sort(results, {}, &Element::name);
                std::string xml;
                for (const auto& [key, value] : results) {
                    xml += "<entry key=\"" + escape_attribute(key) + "\">" +
                           std::get<std::string>(std::get<Value>(value)) + "</entry>\n";
                }
                return Signals{{"entries", Value{std::move(xml)}}};
            });
    }
    return {};
}

} // namespace formewright::markdown
