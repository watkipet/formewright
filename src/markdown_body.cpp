// SPDX-License-Identifier: Apache-2.0
#include "markdown_syntax.hpp"

#include <algorithm>
#include <set>
#include <stdexcept>

namespace formewright::markdown {
using namespace peachpup::runtime;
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

BlockPtr code_draft(std::string code, std::string_view language = {}, std::string_view attributes = {}) {
    static const auto prototype = Block::values("Code block", {{"text", Value{std::string{}}},
        {"language", Value{std::string{}}}, {"attributes", Value{std::string{}}}}, "formewright.code");
    return prototype->with_values({{"text", Value{std::move(code)}},
        {"language", Value{std::string(language)}}, {"attributes", Value{std::string(attributes)}}});
}

ParsedBlock fenced_code(std::span<const std::string_view> lines, const Fence& open) {
    auto info = open.info;
    std::string_view language;
    if (!info.empty() && !info.starts_with('{')) {
        language = info.substr(0, info.find_first_of(" \t"));
        info = trim(info.substr(language.size()));
    }
    if (info.starts_with('{') && !parse_attributes(info)) {
        throw std::runtime_error("invalid fenced code block attributes");
    }

    std::string code;
    for (std::size_t i = 1; i < lines.size(); ++i) {
        if (closes(open, lines[i])) {
            return {code_draft(std::move(code), language, info), i + 1};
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
    return {code_draft(std::move(code)), i};
}

std::optional<std::string> figure(std::string_view paragraph, const References& refs) {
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
    return xml;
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
    std::string_view target;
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
    const auto raw = trim(line.substr(colon + 2));
    if (auto target = link_target(raw); target && !target->source.empty()) {
        return Reference{key, raw};
    }
    return std::nullopt;
}

BlockPtr reference_definitions(std::string_view text) {
    std::vector<BlockPtr> definitions;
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
                static const auto prototype = Block::values("Reference definition", {
                    {"offset", Value{std::int64_t{0}}}, {"key", Value{std::string{}}},
                    {"target", Value{std::string{}}}}, "formewright.reference-definition");
                definitions.push_back(prototype->with_values({
                    {"offset", Value{static_cast<std::int64_t>(line.data() - text.data())}},
                    {"key", Value{std::move(def->key)}}, {"target", Value{std::string(def->target)}}}));
            } else {
                boundary = atx_heading(line).has_value();
            }
        }
    }
    return draft_children("Reference definitions", std::move(definitions));
}

class BodyDraft {
public:
    BodyDraft(std::string_view source, BlockPtr definitions) {
        for (const auto& entry : read_values(std::move(definitions))) {
            const auto& definition = draft_fields(std::get<BlockPtr>(std::get<Value>(entry.signal)));
            const auto offset = field<std::int64_t>(definition, "offset");
            if (offset < 0 || static_cast<std::size_t>(offset) >= source.size()) {
                throw std::invalid_argument("reference definition offset is outside the Markdown source");
            }
            definitions_.insert(source.data() + offset);
        }
    }

    BlockPtr parse(std::string_view text, bool plain = false, unsigned depth = 0) const {
        if (depth > 128) {
            throw std::runtime_error("Markdown block nesting exceeds 128 levels");
        }
        const auto all = split_lines(text);
        std::vector<BlockPtr> blocks;
        for (auto lines = std::span<const std::string_view>(all); !lines.empty();) {
            if (trim(lines.front()).empty() || definitions_.contains(lines.front().data())) {
                lines = lines.subspan(1);
                continue;
            }
            auto block = parse_block(lines, plain, depth);
            blocks.push_back(std::move(block.draft));
            lines = lines.subspan(block.consumed);
        }
        return draft_children("Markdown body draft", std::move(blocks));
    }

private:
    // Positions distinguish actual definitions from the same text inside nested source.
    std::set<const char*, std::less<>> definitions_;

    ParsedBlock heading(Heading header, std::size_t consumed) const {
        std::string_view attributes;
        auto text = header.label;
        if (text.ends_with('}')) {
            auto start = text.rfind('{');
            if (start != std::string_view::npos && (start == 0 || text[start - 1] == ' ')) {
                if (parse_attributes(text.substr(start))) {
                    attributes = text.substr(start);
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
        static const auto prototype = Block::values("Heading", {{"inline-source", Value{std::string{}}},
            {"level", Value{std::int64_t{1}}}, {"attributes", Value{std::string{}}}}, "formewright.heading");
        return {prototype->with_values({{"inline-source", Value{std::string(text)}},
            {"level", Value{static_cast<std::int64_t>(header.level)}},
            {"attributes", Value{std::string(attributes)}}}), consumed};
    }

    ParsedBlock parse_block(std::span<const std::string_view> lines, bool plain, unsigned depth) const {
        const auto line = lines.front();
        if (auto open = fence(line)) {
            return fenced_code(lines, *open);
        }
        if (auto header = atx_heading(line)) {
            return heading(*header, 1);
        }
        if (!indented(line) && lines.size() >= 2) {
            if (auto grid = table(lines)) {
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
            static const auto rule = Block::values("Horizontal rule", {}, "formewright.rule");
            return {rule, 1};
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
            static const auto prototype = Block::values("Block quote",
                {{"body", Value{Block::values("Empty body", {})}}}, "formewright.quote");
            return {prototype->with_values({{"body", Value{parse(quote, false, depth + 1)}}}), i};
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
        static const auto text_template = Block::values("Paragraph", {{"inline-source", Value{std::string{}}}},
                                                        "formewright.paragraph");
        static const auto list_template = Block::values("Plain", {{"inline-source", Value{std::string{}}}},
                                                        "formewright.plain");
        return {(plain ? list_template : text_template)->with_values({{"inline-source", Value{std::move(paragraph)}}}), i};
    }
};

class BodyXml {
public:
    BodyXml(BlockPtr references, const ExecutionContext& execution) : execution_(execution) {
        for (const auto& entry : read_values(std::move(references))) {
            auto target = link_target(std::get<std::string>(std::get<Value>(entry.signal)));
            if (!target) {
                throw std::invalid_argument("invalid target for reference " + entry.name);
            }
            refs_.emplace(entry.name, std::move(*target));
        }
    }

    std::string render(BlockPtr draft) {
        std::string xml;
        for (const auto& entry : read_values(std::move(draft))) {
            xml += render_node(std::get<BlockPtr>(std::get<Value>(entry.signal)));
        }
        return xml;
    }

private:
    const ExecutionContext& execution_;
    References refs_;
    std::set<std::string> ids_;

    std::string heading(const DraftFields& fields) {
        const auto& text = field<std::string>(fields, "inline-source");
        auto attrs = parse_attributes(field<std::string>(fields, "attributes")).value_or(Attributes{});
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
        return "<Header" + attribute_xml(attrs) + " level=\"" +
            std::to_string(field<std::int64_t>(fields, "level")) + "\">" + inline_xml(text, refs_) + "</Header>\n";
    }

    std::string render_node(const BlockPtr& node) {
        if (node->name == "Table") {
            return table_xml(node, refs_, execution_);
        }
        const auto& fields = draft_fields(node);
        if (node->name == "Horizontal rule") {
            return "<HorizontalRule />\n";
        }
        if (node->name == "Heading") {
            return heading(fields);
        }
        if (node->name == "Code block") {
            auto attrs = parse_attributes(field<std::string>(fields, "attributes")).value_or(Attributes{});
            const auto& language = field<std::string>(fields, "language");
            if (!language.empty()) {
                attrs.classes.insert(attrs.classes.begin(), language);
            }
            return code_xml(field<std::string>(fields, "text"), attrs);
        }
        if (node->name == "Block quote") {
            return "<BlockQuote>\n" + render(field<BlockPtr>(fields, "body")) + "</BlockQuote>\n";
        }
        if (node->name == "Ordered list" || node->name == "Bullet list") {
            const bool ordered = node->name == "Ordered list";
            std::string xml = ordered
                ? "<OrderedList start=\"" + field<std::string>(fields, "start") +
                    "\" number-style=\"Decimal\" number-delim=\"" +
                    field<std::string>(fields, "delimiter") + "\">\n"
                : "<BulletList>\n";
            for (const auto& entry : read_values(field<BlockPtr>(fields, "items"))) {
                xml += "<item>\n" + render(std::get<BlockPtr>(std::get<Value>(entry.signal))) + "</item>\n";
            }
            xml += ordered ? "</OrderedList>\n" : "</BulletList>\n";
            return xml;
        }
        if (node->name != "Plain" && node->name != "Paragraph") {
            throw std::invalid_argument("unknown Markdown draft node " + node->name);
        }
        const auto& text = field<std::string>(fields, "inline-source");
        if (auto image = figure(text, refs_)) {
            return std::move(*image);
        }
        const std::string tag = node->name == "Plain" ? "Plain" : "Para";
        return "<" + tag + ">" + inline_xml(text, refs_) + "</" + tag + ">\n";
    }
};

BlockPtr reference_index(BlockPtr definitions) {
    std::map<std::string, std::string, std::less<>> by_name;
    for (const auto& entry : read_values(std::move(definitions))) {
        const auto& definition = draft_fields(std::get<BlockPtr>(std::get<Value>(entry.signal)));
        by_name.insert_or_assign(field<std::string>(definition, "key"), field<std::string>(definition, "target"));
    }
    std::vector<Element> entries;
    for (auto& [key, target] : by_name) {
        entries.push_back({key, Value{std::move(target)}});
    }
    return Block::values("Reference index", std::move(entries));
}

} // namespace

BlockPtr body_node(std::string_view key) {
    if (key == "markdown.body.classify") {
        return Block::primitive("Classify reference definitions",
            {{{"source", Type::text}}, {{"definitions", Type::block}}}, [](const Signals& in) {
                return Signals{{"definitions", Value{reference_definitions(field<std::string>(in, "source"))}}};
            });
    }
    if (key == "markdown.body.draft") {
        return Block::primitive("Build Markdown draft with inline slots",
            {{{"source", Type::text}, {"definitions", Type::block}}, {{"draft", Type::block}}}, [](const Signals& in) {
                const auto& source = field<std::string>(in, "source");
                const auto& definitions = field<BlockPtr>(in, "definitions");
                return Signals{{"draft", Value{BodyDraft(source, definitions).parse(source)}}};
            });
    }
    if (key == "markdown.body.index") {
        return Block::primitive("Index reference targets",
            {{{"definitions", Type::block}}, {{"references", Type::block}}}, [](const Signals& in) {
                return Signals{{"references", Value{reference_index(field<BlockPtr>(in, "definitions"))}}};
            });
    }
    if (key == "markdown.body.render") {
        return Block::primitive("Resolve inline slots and emit XML",
            {{{"draft", Type::block}, {"references", Type::block}}, {{"blocks", Type::text}}},
            [](const Signals& in, const ExecutionContext& execution) {
                return Signals{{"blocks", Value{BodyXml(field<BlockPtr>(in, "references"), execution)
                    .render(field<BlockPtr>(in, "draft"))}}};
            });
    }
    return {};
}

} // namespace formewright::markdown
