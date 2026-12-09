// SPDX-License-Identifier: Apache-2.0
#include "markdown_syntax.hpp"

#include <algorithm>
#include <stdexcept>

namespace formewright::markdown {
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

std::string flow_list(std::string_view source, std::size_t line) {
    if (!source.ends_with(']')) {
        throw metadata_error("unclosed inline metadata list", line);
    }
    source = trim(source.substr(1, source.size() - 2));
    std::string xml = "<MetaList>";
    if (source.empty()) {
        return xml + "</MetaList>";
    }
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
            xml += scalar(trim(source.substr(start, i - start)), line);
            start = i + 1;
        }
    }
    if (start < source.size()) {
        xml += scalar(trim(source.substr(start)), line);
    }
    return xml + "</MetaList>";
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

std::string metadata_xml(std::string_view source) {
    std::map<std::string, std::string, std::less<>> entries;
    const auto lines = split_lines(source);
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
        std::string xml;
        if (value.empty() && i < lines.size() && trim(lines[i]).starts_with("- ")) {
            xml = "<MetaList>";
            while (i < lines.size() && trim(lines[i]).starts_with("- ")) {
                xml += scalar(trim(trim(lines[i]).substr(2)), i);
                ++i;
            }
            xml += "</MetaList>";
        } else if (value.starts_with('[')) {
            xml = flow_list(value, pos);
        } else {
            xml = scalar(value, pos);
        }
        if (!entries.emplace(key, std::move(xml)).second) {
            throw metadata_error("duplicate name " + key, pos);
        }
    }
    std::string xml;
    for (const auto& [key, value] : entries) {
        xml += "<entry key=\"" + escape_attribute(key) + "\">" + value + "</entry>\n";
    }
    return xml;
}

} // namespace formewright::markdown
