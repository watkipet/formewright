// SPDX-License-Identifier: Apache-2.0
#include "markdown_syntax.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace formewright::markdown {
namespace {
constexpr auto missing = std::string_view::npos;

bool space(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

bool word(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || static_cast<unsigned char>(c) >= 0x80;
}

std::size_t run(std::string_view text, std::size_t at, char marker) {
    const auto end = text.find_first_not_of(marker, at);
    return (end == missing ? text.size() : end) - at;
}

std::size_t balanced_end(std::string_view text, std::size_t open, char start, char end) {
    std::size_t depth = 1;
    for (auto i = open + 1; i < text.size(); ++i) {
        if (text[i] == '\\' && i + 1 < text.size()) {
            ++i;
        } else if (text[i] == start) {
            ++depth;
        } else if (text[i] == end && --depth == 0) {
            return i;
        }
    }
    return missing;
}

bool escapable(char c) {
    return !word(c) && !space(c);
}

std::string utf8(std::uint32_t codepoint) {
    std::string result;
    if (codepoint < 0x80) {
        result += static_cast<char>(codepoint);
    } else if (codepoint < 0x800) {
        result += static_cast<char>(0xc0 | (codepoint >> 6));
        result += static_cast<char>(0x80 | (codepoint & 0x3f));
    } else {
        if (codepoint >= 0x10000) {
            result += static_cast<char>(0xf0 | (codepoint >> 18));
            result += static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f));
        } else {
            result += static_cast<char>(0xe0 | (codepoint >> 12));
        }
        result += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f));
        result += static_cast<char>(0x80 | (codepoint & 0x3f));
    }
    return result;
}

bool xml_character(std::uint32_t c) {
    return c == '\t' || c == '\n' || c == '\r' ||
           (c >= 0x20 && c <= 0xd7ff) || (c >= 0xe000 && c <= 0xfffd) ||
           (c >= 0x10000 && c <= 0x10ffff);
}

std::optional<std::string> entity(std::string_view name) {
    if (name.starts_with('#')) {
        name.remove_prefix(1);
        const bool hex = name.starts_with('x') || name.starts_with('X');
        if (hex) {
            name.remove_prefix(1);
        }
        std::uint32_t value = 0;
        const auto [end, error] = std::from_chars(name.data(), name.data() + name.size(),
                                                  value, hex ? 16 : 10);
        if (error == std::errc{} && end == name.data() + name.size() && xml_character(value)) {
            return utf8(value);
        }
    }
    static constexpr std::pair<std::string_view, std::string_view> names[] = {
        {"amp", "&"}, {"apos", "'"}, {"gt", ">"}, {"lt", "<"}, {"quot", "\""},
        {"nbsp", " "}, {"copy", "©"}, {"reg", "®"}, {"trade", "™"}, {"euro", "€"},
        {"cent", "¢"}, {"pound", "£"}, {"yen", "¥"}, {"times", "×"}, {"divide", "÷"},
        {"ndash", "–"}, {"mdash", "—"}, {"hellip", "…"}, {"lsquo", "‘"}, {"rsquo", "’"},
        {"ldquo", "“"}, {"rdquo", "”"}, {"laquo", "«"}, {"raquo", "»"}, {"middot", "·"},
        {"bull", "•"}, {"deg", "°"}, {"eacute", "é"}, {"Eacute", "É"},
        {"Auml", "Ä"}, {"auml", "ä"}, {"ouml", "ö"}, {"uuml", "ü"}, {"szlig", "ß"}
    };
    for (const auto& [key, value] : names) {
        if (key == name) {
            return std::string(value);
        }
    }
    return std::nullopt;
}

std::optional<std::pair<std::string, std::size_t>> entity_at(std::string_view text,
                                                             std::size_t at) {
    const auto end = text.substr(at, 34).find(';');
    if (end != missing) {
        if (auto value = entity(text.substr(at + 1, end - 1))) {
            return std::pair{std::move(*value), at + end + 1};
        }
    }
    return std::nullopt;
}

std::string literal(std::string_view input) {
    std::string result;
    for (std::size_t i = 0; i < input.size();) {
        if (input[i] == '\\' && i + 1 < input.size() && escapable(input[i + 1])) {
            result += input[i + 1];
            i += 2;
            continue;
        }
        if (input[i] == '&') {
            if (auto found = entity_at(input, i)) {
                result += found->first;
                i = found->second;
                continue;
            }
        }
        result += input[i++];
    }
    return result;
}

std::string url_text(std::string_view raw) {
    std::string result;
    for (const char c : literal(raw)) {
        if (space(c) || std::string_view("\"<>[]").find(c) != missing) {
            constexpr std::string_view hex = "0123456789ABCDEF";
            const auto byte = static_cast<unsigned char>(c);
            result += '%';
            result += hex[byte >> 4];
            result += hex[byte & 15];
        } else {
            result += c;
        }
    }
    return result;
}

std::string_view take_title(std::string_view& raw) {
    if (raw.size() < 2 || (raw.back() != '\'' && raw.back() != '"')) {
        return {};
    }
    const char marker = raw.back();
    for (std::size_t i = 0; i + 1 < raw.size(); ++i) {
        if (raw[i] == '\\' && i + 1 < raw.size()) {
            ++i;
        } else if (raw[i] == marker && (i == 0 || space(raw[i - 1]))) {
            auto title = raw.substr(i + 1, raw.size() - i - 2);
            raw = trim(raw.substr(0, i));
            return title;
        }
    }
    return {};
}

std::size_t code_end(std::string_view text, std::size_t start, std::size_t width) {
    for (auto i = text.find('\x60', start); i != missing; i = text.find('\x60', i)) {
        const auto count = run(text, i, '\x60');
        if (count == width) {
            return i;
        }
        i += count;
    }
    return missing;
}

std::size_t destination_end(std::string_view text, std::size_t open) {
    std::size_t depth = 1;
    char quote = '\0';
    for (std::size_t i = open + 1; i < text.size(); ++i) {
        const auto c = text[i];
        if (c == '\\' && i + 1 < text.size()) {
            ++i;
        } else if (quote != '\0') {
            if (c == quote) {
                quote = '\0';
            }
        } else if (c == '<' && i == open + 1) {
            quote = '>';
        } else if ((c == '"' || c == '\'') && i > open + 1 && space(text[i - 1])) {
            quote = c;
        } else if (c == '(') {
            ++depth;
        } else if (c == ')' && --depth == 0) {
            return i;
        }
    }
    return missing;
}

struct Link {
    std::string_view label;
    LinkTarget target;
    std::size_t end;
    enum class Kind { link, image, span } kind;
};

bool can_open(std::string_view text, std::size_t start, std::size_t width, char marker) {
    const auto next = start + width;
    return next < text.size() && !space(text[next]) &&
           (marker != '_' || start == 0 || !word(text[start - 1]));
}

bool can_close(std::string_view text, std::size_t start, std::size_t width, char marker) {
    const auto next = start + width;
    return start > 0 && !space(text[start - 1]) &&
           (marker != '_' || next == text.size() || !word(text[next]));
}

std::size_t emphasis_end(std::string_view text, std::size_t open, std::size_t width, char marker,
                         std::size_t inner = 0) {
    std::vector<std::size_t> opened{width};
    if (inner) {
        opened.push_back(inner);
    }
    for (auto i = open + width + inner; i < text.size();) {
        if (text[i] == '\\' && i + 1 < text.size()) {
            i += 2;
        } else if (text[i] == '\x60') {
            const auto count = run(text, i, '\x60');
            const auto end = code_end(text, i + count, count);
            i = end == missing ? i + count : end + count;
        } else if (text[i] == marker) {
            const auto count = run(text, i, marker);
            auto at = i;
            auto left = count;
            if (can_close(text, i, count, marker) &&
                (count == opened.back() || !can_open(text, i, count, marker) || opened.size() > 1)) {
                while (left >= opened.back()) {
                    const auto consumed = opened.back();
                    opened.pop_back();
                    if (opened.empty()) {
                        return at;
                    }
                    left -= consumed;
                    at += consumed;
                }
            }
            if (left && left <= 3 && (marker != '~' || left == 2) &&
                can_open(text, at, left, marker)) {
                opened.push_back(left);
            }
            i += count;
        } else {
            ++i;
        }
    }
    return missing;
}

std::size_t quote_end(std::string_view text, std::size_t start, char quote) {
    if (!can_open(text, start, 1, '_')) {
        return missing;
    }
    for (auto i = start + 1; i < text.size(); ++i) {
        if (text[i] == '\\' && i + 1 < text.size()) {
            ++i;
        } else if (text[i] == '\x60') {
            const auto count = run(text, i, '\x60');
            const auto end = code_end(text, i + count, count);
            i = (end == missing ? i : end) + count - 1;
        } else if (text[i] == quote && can_close(text, i, 1, '_')) {
            return i;
        }
    }
    return missing;
}

std::size_t attribute_end(std::string_view text, std::size_t start) {
    char quote = '\0';
    for (auto i = start + 1; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\\' && i + 1 < text.size()) {
            ++i;
        } else if (quote != '\0') {
            if (c == quote) {
                quote = '\0';
            }
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '}') {
            return i;
        }
    }
    return missing;
}

void merge_attributes(Attributes& base, Attributes overlay) {
    if (!overlay.id.empty()) {
        base.id = std::move(overlay.id);
    }
    for (auto& name : overlay.classes) {
        base.classes.push_back(std::move(name));
    }
    for (auto& [key, value] : overlay.values) {
        auto existing = std::find_if(base.values.begin(), base.values.end(), [&](const auto& entry) {
            return entry.first == key;
        });
        if (existing == base.values.end()) {
            base.values.emplace_back(std::move(key), std::move(value));
        } else {
            existing->second = std::move(value);
        }
    }
}

bool read_attributes(std::string_view text, std::size_t& at, Attributes& base) {
    if (at == text.size() || text[at] != '{') {
        return false;
    }
    const auto end = attribute_end(text, at);
    if (end != missing) {
        if (auto attributes = parse_attributes(text.substr(at, end - at + 1))) {
            merge_attributes(base, std::move(*attributes));
            at = end + 1;
            return true;
        }
    }
    return false;
}

std::optional<Link> link_at(std::string_view text, std::size_t from, const References& references) {
    const bool is_image = text[from] == '!';
    const auto open = from + (is_image ? 1 : 0);
    if (open == text.size() || text[open] != '[') {
        return std::nullopt;
    }
    const auto close = balanced_end(text, open, '[', ']');
    if (close == missing) {
        return std::nullopt;
    }
    const auto label = text.substr(open + 1, close - open - 1);
    auto at = close + 1;
    std::optional<LinkTarget> target;
    if (at < text.size() && text[at] == '(') {
        const auto dest_end = destination_end(text, at);
        if (dest_end != missing) {
            target = link_target(text.substr(at + 1, dest_end - at - 1));
            at = dest_end + 1;
        }
    } else {
        auto reference = label;
        if (at < text.size() && text[at] == '[') {
            const auto ref_end = balanced_end(text, at, '[', ']');
            if (ref_end != missing) {
                if (ref_end > at + 1) {
                    reference = text.substr(at + 1, ref_end - at - 1);
                }
                at = ref_end + 1;
            }
        }
        auto found = references.find(reference_key(literal(reference)));
        if (found != references.end()) {
            target = found->second;
        }
    }
    if (target) {
        read_attributes(text, at, target->attributes);
        const std::string_view source_key = is_image ? "src" : "href";
        for (const auto& [key, value] : target->attributes.values) {
            if (key == source_key || key == "title") {
                throw std::runtime_error("Markdown link/image attributes cannot also set " + key);
            }
        }
        return Link{label, std::move(*target), at, is_image ? Link::Kind::image : Link::Kind::link};
    }
    if (!is_image && at == close + 1) {
        Attributes attributes;
        if (read_attributes(text, at, attributes)) {
            return Link{label, LinkTarget{{}, {}, std::move(attributes)}, at, Link::Kind::span};
        }
    }
    return std::nullopt;
}

std::optional<Link> autolink(std::string_view text, std::size_t from) {
    const auto end = text.find('>', from + 1);
    if (end == missing) {
        return std::nullopt;
    }
    const auto raw = text.substr(from + 1, end - from - 1);
    if (raw.empty() || raw.find_first_of(" \t\n\r<>") != missing) {
        return std::nullopt;
    }
    std::string source;
    Attributes attributes;
    const auto colon = raw.find(':');
    const auto user = raw.find('@');
    if (colon != missing && colon > 0 && raw.substr(0, colon).find_first_not_of(
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+.-") == missing) {
        source = url_text(raw);
        attributes.classes.emplace_back("uri");
    } else if (user != missing && user > 0 && user + 1 < raw.size() &&
               raw.find('.', user + 1) != missing) {
        source = "mailto:" + url_text(raw);
        attributes.classes.emplace_back("email");
    } else {
        return std::nullopt;
    }
    return Link{raw, LinkTarget{std::move(source), {}, std::move(attributes)}, end + 1, Link::Kind::link};
}

class InlineParser {
public:
    InlineParser(std::string_view source, const References& references, bool xml)
        : source_(source), references_(references), xml_(xml) {}

    std::string render(unsigned depth) const {
        if (depth > 64) {
            throw std::runtime_error("Markdown inline nesting exceeds 64 levels");
        }
        std::string result;
        result.reserve(source_.size());
        for (std::size_t at = 0; at < source_.size();) {
            if (token(at, result, depth)) {
                continue;
            }
            const auto next = source_.find_first_of(" \t\r\n\\\x60*_~[]!<\"'-&.", at + 1);
            const auto end = next == missing ? source_.size() : next;
            append(result, source_.substr(at, end - at));
            at = end;
        }
        return result;
    }

private:
    std::string_view source_;
    const References& references_;
    bool xml_;

    void append(std::string& result, std::string_view text) const {
        if (xml_) {
            result += escape_text(text);
        } else {
            result += text;
        }
    }

    void wrap(std::string& result, std::string_view element, std::string_view content,
              std::string_view attributes = {}) const {
        if (xml_) {
            result += '<';
            result += element;
            result += attributes;
            result += '>';
        }
        result += content;
        if (xml_) {
            result += "</";
            result += element;
            result += '>';
        }
    }

    std::string nested(std::string_view inside, unsigned depth) const {
        return InlineParser(trim(inside), references_, xml_).render(depth + 1);
    }

    void append_break(std::string& result, bool hard) const {
        if (xml_) {
            result += hard ? "<LineBreak />" : "<SoftBreak />";
        } else {
            result += ' ';
        }
    }

    bool code(std::size_t& at, std::string& result) const {
        const auto width = run(source_, at, '\x60');
        const auto end = code_end(source_, at + width, width);
        if (end == missing) {
            append(result, source_.substr(at, width));
            at += width;
            return true;
        }
        std::string content(trim(source_.substr(at + width, end - at - width)));
        if (content.empty()) {
            append(result, source_.substr(at, end + width - at));
            at = end + width;
            return true;
        }
        std::replace(content.begin(), content.end(), '\n', ' ');
        at = end + width;
        Attributes attributes;
        read_attributes(source_, at, attributes);
        wrap(result, "Code", xml_ ? escape_text(content) : content, attribute_xml(attributes));
        return true;
    }

    bool format(std::size_t& at, std::string& result, unsigned depth) const {
        const auto marker = source_[at];
        const auto width = run(source_, at, marker);
        const auto supported = marker == '~' ? width == 2 : width <= 3;
        if (supported && can_open(source_, at, width, marker)) {
            auto outer = width;
            auto end = emphasis_end(source_, at, width, marker);
            if (end == missing && width == 3) {
                for (std::size_t candidate : {1, 2}) {
                    end = emphasis_end(source_, at, candidate, marker, width - candidate);
                    if (end != missing) {
                        outer = candidate;
                        break;
                    }
                }
            }
            if (end != missing) {
                auto inner = nested(source_.substr(at + outer, end - at - outer), depth);
                if (outer == 3 && xml_) {
                    inner = "<Emph>" + std::move(inner) + "</Emph>";
                }
                wrap(result, marker == '~' ? "Strikeout" : (outer == 1 ? "Emph" : "Strong"), inner);
                at = end + outer;
                return true;
            }
        }
        append(result, source_.substr(at, width));
        at += width;
        return true;
    }

    bool link(std::size_t& at, std::string& result, unsigned depth) const {
        const bool automatic = source_[at] == '<';
        const auto parsed = automatic ? autolink(source_, at) : link_at(source_, at, references_);
        if (!parsed) {
            return false;
        }
        auto attributes = attribute_xml(parsed->target.attributes);
        const bool img = parsed->kind == Link::Kind::image;
        if (parsed->kind != Link::Kind::span) {
            if (!parsed->target.source.empty()) {
                attributes += img ? " src=\"" : " href=\"";
                attributes += escape_attribute(parsed->target.source) + '"';
            }
            if (!parsed->target.title.empty()) {
                attributes += " title=\"" + escape_attribute(parsed->target.title) + '"';
            }
        }
        auto inner = automatic ? (xml_ ? escape_text(parsed->label) : std::string(parsed->label))
                               : nested(parsed->label, depth);
        wrap(result, img ? "Image" : (parsed->kind == Link::Kind::span ? "Span" : "Link"),
             inner, attributes);
        at = parsed->end;
        return true;
    }

    void quoted(std::size_t& at, std::string& result, unsigned depth) const {
        const auto quote = source_[at];
        const auto end = quote_end(source_, at, quote);
        if (end == missing) {
            append(result, quote == '\'' ? "’" : "”");
            ++at;
        } else {
            const auto inside = nested(source_.substr(at + 1, end - at - 1), depth);
            if (xml_) {
                wrap(result, "Quoted", inside, quote == '\''
                    ? " quote-type=\"SingleQuote\"" : " quote-type=\"DoubleQuote\"");
            } else {
                result += inside;
            }
            at = end + 1;
        }
    }

    bool token(std::size_t& at, std::string& result, unsigned depth) const {
        const auto c = source_[at];
        if (c == ' ' || c == '\t') {
            const auto end = source_.find_first_not_of(" \t", at);
            if (end != missing && source_[end] == '\n') {
                append_break(result, end - at >= 2);
                at = end + 1;
                skip_indent(at);
            } else {
                result += ' ';
                at = end == missing ? source_.size() : end;
            }
            return true;
        }
        if (c == '\n') {
            append_break(result, false);
            ++at;
            skip_indent(at);
            return true;
        }
        if (c == '\\' && at + 1 < source_.size()) {
            const auto next = source_[at + 1];
            if (next == '\n') {
                append_break(result, true);
            } else if (next == ' ') {
                append(result, " ");
            } else if (escapable(next)) {
                append(result, source_.substr(at + 1, 1));
            } else {
                return false;
            }
            at += 2;
            if (next == '\n') {
                skip_indent(at);
            }
            return true;
        }
        switch (c) {
        case '\x60':
            return code(at, result);
        case '*': case '_': case '~':
            return format(at, result, depth);
        case '[': case '!': case '<':
            return link(at, result, depth);
        case '\'': case '"':
            quoted(at, result, depth);
            return true;
        case '&':
            if (auto decoded = entity_at(source_, at)) {
                append(result, decoded->first);
                at = decoded->second;
                return true;
            }
            break;
        case '-':
            if (source_.substr(at).starts_with("---")) {
                append(result, "—");
                at += 3;
                return true;
            }
            if (source_.substr(at).starts_with("--")) {
                append(result, "–");
                at += 2;
                return true;
            }
            break;
        case '.':
            if (source_.substr(at).starts_with("...")) {
                append(result, "…");
                at += 3;
                return true;
            }
            break;
        default:
            break;
        }
        return false;
    }

    void skip_indent(std::size_t& at) const {
        const auto next = source_.find_first_not_of(" \t", at);
        at = next == missing ? source_.size() : next;
    }
};
} // namespace

std::optional<LinkTarget> link_target(std::string_view raw) {
    raw = trim(raw);
    Attributes attributes;
    for (auto at = raw.find('{'); at != missing; at = raw.find('{', at + 1)) {
        if (at > 0 && space(raw[at - 1])) {
            auto end = at;
            if (read_attributes(raw, end, attributes) && end == raw.size()) {
                raw = trim(raw.substr(0, at));
                break;
            }
            attributes = {};
        }
    }
    const auto title = take_title(raw);
    if (raw.starts_with('<')) {
        if (!raw.ends_with('>')) {
            return std::nullopt;
        }
        raw.remove_prefix(1);
        raw.remove_suffix(1);
    }
    return LinkTarget{url_text(raw), literal(title), std::move(attributes)};
}

std::optional<Image> image(std::string_view text, const References& references) {
    text = trim(text);
    if (!text.starts_with("![")) {
        return std::nullopt;
    }
    if (auto parsed = link_at(text, 0, references); parsed && parsed->end == text.size()) {
        return Image{std::string(parsed->label), std::move(parsed->target.source),
                     std::move(parsed->target.title), std::move(parsed->target.attributes)};
    }
    return std::nullopt;
}

std::string inline_xml(std::string_view text, const References& references) {
    return InlineParser(trim(text), references, true).render(0);
}

std::string inline_text(std::string_view text, const References& references) {
    return InlineParser(trim(text), references, false).render(0);
}

} // namespace formewright::markdown
