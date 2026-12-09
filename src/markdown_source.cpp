// SPDX-License-Identifier: Apache-2.0
#include "markdown_syntax.hpp"

#include <algorithm>
#include <cstdint>
#include <set>
#include <stdexcept>

namespace formewright::markdown {
namespace {

bool white(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

bool letter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool name_char(char c) {
    return letter(c) || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
}

void attr(std::string& xml, std::string_view key, std::string_view value) {
    xml += ' ';
    xml += key;
    xml += "=\"";
    xml += escape_attribute(value);
    xml += '"';
}

std::string escape(std::string_view text, bool attribute) {
    std::string result;
    for (char c : text) {
        switch (c) {
        case '&': result += "&amp;"; break;
        case '<': result += "&lt;"; break;
        case '>': result += "&gt;"; break;
        case '"': result += attribute ? "&quot;" : "\""; break;
        case '\t': result += attribute ? "&#9;" : "\t"; break;
        case '\n': result += attribute ? "&#10;" : "\n"; break;
        case '\r': result += "&#13;"; break;
        default: result += c;
        }
    }
    return result;
}

void invalid_character(std::size_t byte) {
    throw std::runtime_error("invalid UTF-8 or XML character at byte " + std::to_string(byte + 1));
}

void validate_utf8(std::string_view source) {
    for (std::size_t at = 0; at < source.size();) {
        const auto lead = static_cast<unsigned char>(source[at]);
        std::uint32_t cp = lead;
        std::size_t size = 1;
        std::uint32_t minimum = 0;
        if (lead >= 0x80) {
            if (lead >= 0xC2 && lead <= 0xDF) {
                cp = lead & 0x1F;
                size = 2;
                minimum = 0x80;
            } else if (lead >= 0xE0 && lead <= 0xEF) {
                cp = lead & 0x0F;
                size = 3;
                minimum = 0x800;
            } else if (lead >= 0xF0 && lead <= 0xF4) {
                cp = lead & 0x07;
                size = 4;
                minimum = 0x10000;
            } else {
                invalid_character(at);
            }
        }
        if (source.size() - at < size) {
            invalid_character(at);
        }
        for (std::size_t i = 1; i < size; ++i) {
            const auto byte = static_cast<unsigned char>(source[at + i]);
            if ((byte & 0xC0) != 0x80) {
                invalid_character(at + i);
            }
            cp = (cp << 6) | (byte & 0x3F);
        }
        const bool valid_xml = cp == 9 || cp == 10 || cp == 13 ||
            (cp >= 0x20 && cp <= 0xD7FF) ||
            (cp >= 0xE000 && cp <= 0xFFFD) ||
            (cp >= 0x10000 && cp <= 0x10FFFF);
        if (cp < minimum || !valid_xml) {
            invalid_character(at);
        }
        at += size;
    }
}

} // namespace

std::string_view trim(std::string_view text) {
    while (!text.empty() && white(text.front())) {
        text.remove_prefix(1);
    }
    while (!text.empty() && white(text.back())) {
        text.remove_suffix(1);
    }
    return text;
}

std::string escape_text(std::string_view text) {
    return escape(text, false);
}

std::string escape_attribute(std::string_view text) {
    return escape(text, true);
}

std::optional<Attributes> parse_attributes(std::string_view text) {
    text = trim(text);
    if (!text.starts_with('{') || !text.ends_with('}')) {
        return std::nullopt;
    }
    text = trim(text.substr(1, text.size() - 2));
    Attributes attributes;
    std::set<std::string_view> keys;
    while (!text.empty()) {
        if (text.front() == '#' || text.front() == '.') {
            const auto end = text.find_first_of(" \t\n");
            const auto token = text.substr(0, end);
            if (token.size() < 2 || token.find_first_of("{}\"'=") != std::string_view::npos) {
                return std::nullopt;
            }
            if (token.front() == '#') {
                if (!attributes.id.empty()) {
                    return std::nullopt;
                }
                attributes.id = token.substr(1);
            } else {
                attributes.classes.emplace_back(token.substr(1));
            }
            text.remove_prefix(token.size());
        } else {
            const auto equals = text.find('=');
            if (equals == 0 || equals == std::string_view::npos) {
                return std::nullopt;
            }
            const auto key = text.substr(0, equals);
            if ((!letter(key.front()) && key.front() != '_') ||
                !std::ranges::all_of(key, name_char) || key == "id" || key == "class" || key == "xmlns" ||
                !keys.insert(key).second) {
                return std::nullopt;
            }
            text.remove_prefix(equals + 1);
            if (text.empty() || white(text.front())) {
                return std::nullopt;
            }
            std::string value;
            if (text.front() == '"' || text.front() == '\'') {
                const char quote = text.front();
                text.remove_prefix(1);
                while (!text.empty() && text.front() != quote) {
                    if (text.front() == '\\' && text.size() > 1 && text[1] == quote) {
                        text.remove_prefix(1);
                    }
                    value += text.front();
                    text.remove_prefix(1);
                }
                if (text.empty()) {
                    return std::nullopt;
                }
                text.remove_prefix(1);
                if (!text.empty() && !white(text.front())) {
                    return std::nullopt;
                }
            } else {
                const auto token = text.substr(0, text.find_first_of(" \t\n"));
                if (token.find_first_of("{}\"'") != std::string_view::npos) {
                    return std::nullopt;
                }
                value = token;
                text.remove_prefix(token.size());
            }
            attributes.values.emplace_back(key, std::move(value));
        }
        text = trim(text);
    }
    return attributes;
}

std::string attribute_xml(const Attributes& attributes) {
    std::string xml;
    if (!attributes.id.empty()) {
        attr(xml, "id", attributes.id);
    }
    if (!attributes.classes.empty()) {
        std::string classes;
        for (const auto& name : attributes.classes) {
            if (!classes.empty()) {
                classes += ' ';
            }
            classes += name;
        }
        attr(xml, "class", classes);
    }
    for (const auto& [key, value] : attributes.values) {
        attr(xml, key, value);
    }
    return xml;
}

std::string reference_key(std::string_view text) {
    std::string key;
    bool space = false;
    for (char c : trim(text)) {
        if (white(c)) {
            space = true;
        } else {
            if (space) {
                key += ' ';
                space = false;
            }
            key += c >= 'A' && c <= 'Z' ? static_cast<char>(c + 'a' - 'A') : c;
        }
    }
    return key;
}

std::vector<std::string_view> split_lines(std::string_view source) {
    std::vector<std::string_view> lines;
    while (!source.empty()) {
        auto line = source.substr(0, source.find('\n'));
        lines.push_back(line);
        if (line.size() == source.size()) {
            break;
        }
        source.remove_prefix(line.size() + 1);
    }
    return lines;
}

std::string normalize_source(std::string_view text) {
    validate_utf8(text);
    if (text.starts_with("\xEF\xBB\xBF")) {
        text.remove_prefix(3);
    }
    std::string result;
    result.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\r') {
            result += text[i];
        } else {
            result += '\n';
            if (i + 1 < text.size() && text[i + 1] == '\n') {
                ++i;
            }
        }
    }
    return result;
}

} // namespace formewright::markdown
