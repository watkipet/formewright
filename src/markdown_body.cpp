// SPDX-License-Identifier: Apache-2.0
#include "markdown_syntax.hpp"

#include <algorithm>
#include <set>
#include <stdexcept>

namespace formewright::markdown {
namespace {

std::string_view block_line(std::string_view line) {
    const auto first = line.find_first_not_of(' ');
    if (first <= 3) {
        line.remove_prefix(first);
    }
    return line;
}

struct Fence {
    char marker;
    std::size_t width;
    std::size_t indentation;
    std::string_view info;
};

std::optional<Fence> fence(std::string_view source) {
    const auto line = block_line(source);
    if (!line.starts_with('~') && !line.starts_with('`')) {
        return std::nullopt;
    }
    const auto width = std::min(line.find_first_not_of(line.front()), line.size());
    if (width < 3) {
        return std::nullopt;
    }
    auto info = trim(line.substr(width));
    if (line.front() == '`' && info.find('`') != std::string_view::npos) {
        return std::nullopt;
    }
    return Fence{line.front(), width, source.size() - line.size(), info};
}

bool closes(const Fence& open, std::string_view line) {
    auto candidate = fence(line);
    return candidate && candidate->marker == open.marker && candidate->width >= open.width &&
           candidate->info.empty();
}

std::string code_xml(std::string_view text, const Attributes& attrs = {}) {
    return "<CodeBlock" + attribute_xml(attrs) + ">" + escape_text(text) + "</CodeBlock>\n";
}

ParsedBlock fenced_code(std::span<const std::string_view> lines, const Fence& open) {
    Attributes attrs;
    auto info = open.info;
    std::string_view language;
    if (!info.empty() && !info.starts_with('{')) {
        language = info.substr(0, info.find_first_of(" \t"));
        info = trim(info.substr(language.size()));
    }
    if (info.starts_with('{')) {
        auto parsed = parse_attributes(info);
        if (!parsed) {
            throw std::runtime_error("invalid fenced code block attributes");
        }
        attrs = std::move(*parsed);
    }
    if (!language.empty()) {
        attrs.classes.insert(attrs.classes.begin(), std::string(language));
    }

    std::string code;
    for (std::size_t i = 1; i < lines.size(); ++i) {
        if (closes(open, lines[i])) {
            return {code_xml(code, attrs), i + 1};
        }
        if (i > 1) {
            code += '\n';
        }
        auto line = lines[i];
        auto spaces = std::min(line.find_first_not_of(' '), line.size());
        line.remove_prefix(std::min(spaces, open.indentation));
        code += line;
    }
    throw std::runtime_error("unclosed fenced code block");
}

std::optional<std::string_view> indented(std::string_view line) {
    if (line.starts_with("    ")) {
        return line.substr(4);
    }
    if (line.starts_with('\t')) {
        return line.substr(1);
    }
    return std::nullopt;
}

ParsedBlock indented_code(std::span<const std::string_view> lines) {
    std::string code;
    std::size_t blanks = 0;
    std::size_t i = 0;
    for (; i < lines.size(); ++i) {
        auto line = lines[i];
        if (trim(line).empty()) {
            ++blanks;
        } else if (auto text = indented(line)) {
            code.append((i == 0 ? 0 : 1) + blanks, '\n');
            code += *text;
            blanks = 0;
        } else {
            break;
        }
    }
    return {code_xml(code), i};
}

std::optional<ParsedBlock> figure(std::string_view paragraph, const References& refs) {
    auto found = image(trim(paragraph), refs);
    if (!found || trim(found->label).empty()) {
        return std::nullopt;
    }
    auto data = std::move(*found);
    Attributes figure_attrs;
    figure_attrs.id = std::exchange(data.attributes.id, {});
    auto label = inline_xml(data.label, refs);
    std::string xml = "<Figure" + attribute_xml(figure_attrs) + ">\n<Caption>\n<Plain>" +
        label + "</Plain>\n</Caption>\n<Plain><Image" + attribute_xml(data.attributes);
    xml += " src=\"" + escape_attribute(data.source) + '"';
    if (!data.title.empty()) {
        xml += " title=\"" + escape_attribute(data.title) + '"';
    }
    xml += '>' + label + "</Image></Plain>\n</Figure>\n";
    return ParsedBlock{std::move(xml), 0};
}

bool horizontal_rule(std::string_view source) {
    auto line = trim(block_line(source));
    if (line.empty() || indented(source)) {
        return false;
    }
    const char marker = line.front();
    if (marker != '*' && marker != '-' && marker != '_') {
        return false;
    }
    return std::ranges::count(line, marker) >= 3 &&
           std::ranges::all_of(line, [=](char c) { return c == marker || c == ' ' || c == '\t'; });
}

unsigned setext_level(std::string_view source) {
    auto line = trim(block_line(source));
    if (line.empty() || indented(source)) {
        return 0;
    }
    const char marker = line.front();
    if ((marker != '=' && marker != '-') ||
        !std::ranges::all_of(line, [=](char c) { return c == marker; })) {
        return 0;
    }
    return marker == '=' ? 1 : 2;
}

std::string automatic_id(std::string_view text) {
    std::string id;
    bool space = false;
    auto add = [&](std::string_view part) {
        if (space && !id.empty()) {
            id += '-';
        }
        space = false;
        id += part;
    };
    for (std::size_t i = 0; i < text.size();) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c >= 0x80) {
            const std::size_t width = c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
            auto character = text.substr(i, width);
            // Match the usual punctuation produced by Markdown typography and common spaces.
            if (character == "\xC2\xA0") {
                space = true;
            } else if (!character.starts_with("\xE2\x80") && character != "\xE2\x88\x92") {
                add(character);
            }
            i += width;
            continue;
        }
        ++i;
        if (c >= 'A' && c <= 'Z') {
            const char lower = static_cast<char>(c + 'a' - 'A');
            add(std::string_view(&lower, 1));
        } else if (c >= 'a' && c <= 'z') {
            add(text.substr(i - 1, 1));
        } else if (!id.empty() && (c == '-' || c == '_' || c == '.' || (c >= '0' && c <= '9'))) {
            add(text.substr(i - 1, 1));
        } else if (!id.empty() && (c == ' ' || c == '\t' || c == '\n')) {
            space = true;
        }
    }
    return id.empty() ? "section" : id;
}

struct Heading {
    unsigned level;
    std::string_view label;
};

std::optional<Heading> atx_heading(std::string_view source) {
    auto line = block_line(source);
    if (!line.starts_with('#')) {
        return std::nullopt;
    }
    const auto width = std::min(line.find_first_not_of('#'), line.size());
    if (width > 6 || (width < line.size() && line[width] != ' ' && line[width] != '\t')) {
        return std::nullopt;
    }
    return Heading{static_cast<unsigned>(width), trim(line.substr(width))};
}

struct Reference {
    std::string key;
    LinkTarget target;
};

std::optional<Reference> reference_definition(std::string_view source) {
    auto line = block_line(source);
    if (!line.starts_with('[') || line.starts_with("[^")) {
        return std::nullopt;
    }
    auto colon = line.find("]:");
    if (colon == std::string_view::npos) {
        return std::nullopt;
    }
    const auto key = reference_key(line.substr(1, colon - 1));
    if (key.empty() || key.find_first_of("[]") != std::string::npos) {
        return std::nullopt;
    }
    if (auto target = link_target(trim(line.substr(colon + 2)));
        target && !target->source.empty()) {
        return Reference{key, std::move(*target)};
    }
    return std::nullopt;
}

class Body {
public:
    explicit Body(std::string_view text) {
        std::optional<Fence> open;
        bool boundary = true;
        for (auto line : split_lines(text)) {
            if (open) {
                if (closes(*open, line)) {
                    open.reset();
                    boundary = true;
                }
                continue;
            }
            if (trim(line).empty()) {
                boundary = true;
            } else if (boundary) {
                if (auto opening = fence(line)) {
                    open = opening;
                } else if (auto def = reference_definition(line)) {
                    refs_.insert_or_assign(std::move(def->key), std::move(def->target));
                    definitions_.insert(line.data());
                } else {
                    boundary = atx_heading(line).has_value();
                }
            }
        }
    }

    std::string parse(std::string_view text, bool plain = false, unsigned depth = 0) {
        if (depth > 128) {
            throw std::runtime_error("Markdown block nesting exceeds 128 levels");
        }
        const auto all = split_lines(text);
        std::string xml;
        for (auto lines = std::span<const std::string_view>(all); !lines.empty();) {
            if (trim(lines.front()).empty() || definitions_.contains(lines.front().data())) {
                lines = lines.subspan(1);
                continue;
            }
            auto block = parse_block(lines, plain, depth);
            xml += block.xml;
            lines = lines.subspan(block.consumed);
        }
        return xml;
    }

private:
    References refs_;
    // Positions in the original source distinguish definitions from identical
    // text in a paragraph or a fenced example.
    std::set<const char*, std::less<>> definitions_;
    std::set<std::string> ids_;

    ParsedBlock heading(Heading header, std::size_t consumed) {
        Attributes attrs;
        auto text = header.label;
        if (text.ends_with('}')) {
            auto start = text.rfind('{');
            if (start != std::string_view::npos && (start == 0 || text[start - 1] == ' ')) {
                if (auto parsed = parse_attributes(text.substr(start))) {
                    attrs = std::move(*parsed);
                    text = trim(text.substr(0, start));
                }
            }
        }
        if (consumed == 1) {
            auto close = text.find_last_not_of('#');
            if (close == std::string_view::npos) {
                text = {};
            } else if (close + 1 < text.size() && (text[close] == ' ' || text[close] == '\t')) {
                text = trim(text.substr(0, close + 1));
            }
        }
        if (attrs.id.empty()) {
            const auto base = automatic_id(inline_text(text, refs_));
            attrs.id = base;
            for (std::size_t n = 1; ids_.contains(attrs.id); ++n) {
                attrs.id = base + '-' + std::to_string(n);
            }
        }
        ids_.insert(attrs.id);
        if (std::ranges::any_of(attrs.values, [](const auto& item) { return item.first == "level"; })) {
            throw std::runtime_error("heading attribute 'level' is reserved");
        }
        return {"<Header" + attribute_xml(attrs) + " level=\"" +
                std::to_string(header.level) + "\">" + inline_xml(text, refs_) + "</Header>\n",
                consumed};
    }

    ParsedBlock parse_block(std::span<const std::string_view> lines, bool plain, unsigned depth) {
        const auto line = lines.front();
        if (auto open = fence(line)) {
            return fenced_code(lines, *open);
        }
        if (auto header = atx_heading(line)) {
            return heading(*header, 1);
        }
        if (!indented(line) && lines.size() >= 2) {
            if (auto grid = table(lines, refs_)) {
                return std::move(*grid);
            }
            if (const auto level = setext_level(lines[1]); level != 0) {
                return heading({level, trim(line)}, 2);
            }
        }
        if (indented(line)) {
            return indented_code(lines);
        }
        if (horizontal_rule(line)) {
            return {"<HorizontalRule />\n", 1};
        }
        if (block_line(line).starts_with('>')) {
            std::string quote;
            std::size_t i = 0;
            for (; i < lines.size() && !trim(lines[i]).empty(); ++i) {
                auto content = block_line(lines[i]);
                if (content.starts_with('>')) {
                    content.remove_prefix(1);
                    if (content.starts_with(' ') || content.starts_with('\t')) {
                        content.remove_prefix(1);
                    }
                }
                quote += content;
                quote += '\n';
            }
            return {"<BlockQuote>\n" + parse(quote, false, depth + 1) + "</BlockQuote>\n", i};
        }
        if (auto items = list(lines, [&](std::string_view item, bool tight) {
                return parse(item, tight, depth + 1);
            })) {
            return std::move(*items);
        }

        std::string paragraph(block_line(line));
        std::size_t i = 1;
        for (; i < lines.size(); ++i) {
            if (trim(lines[i]).empty() || definitions_.contains(lines[i].data()) ||
                (depth > 0 && starts_list(lines[i]))) {
                break;
            }
            paragraph += '\n';
            paragraph += block_line(lines[i]);
        }
        if (auto whole_figure = figure(paragraph, refs_)) {
            whole_figure->consumed = i;
            return std::move(*whole_figure);
        }
        const std::string tag = plain ? "Plain" : "Para";
        return {"<" + tag + ">" + inline_xml(paragraph, refs_) + "</" + tag + ">\n", i};
    }
};

} // namespace

std::string body_xml(std::string_view source) {
    return Body(source).parse(source);
}

} // namespace formewright::markdown
