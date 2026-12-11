// SPDX-License-Identifier: Apache-2.0
#include "markdown_syntax.hpp"
#include "agent_batch.hpp"
#include "markdown_graph.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <numeric>

namespace formewright::markdown {
namespace {

bool horizontal_space(char character) {
    return character == ' ' || character == '\t';
}

struct Margin {
    std::size_t bytes = 0;
    std::size_t columns = 0;
};

std::size_t advance_column(std::size_t column, char character) {
    constexpr std::size_t tab_stop = 4;
    return (character == '\t') ? column + tab_stop - column % tab_stop : column + 1;
}

Margin margin(std::string_view text, std::size_t offset = 0, std::size_t column = 0) {
    Margin result{offset, column};
    while (result.bytes < text.size() && horizontal_space(text[result.bytes])) {
        result.columns = advance_column(result.columns, text[result.bytes]);
        ++result.bytes;
    }
    return result;
}

std::string remove_margin(std::string_view text, std::size_t target) {
    std::size_t column = 0;
    while (!text.empty() && column < target && horizontal_space(text.front())) {
        column = advance_column(column, text.front());
        text.remove_prefix(1);
    }
    return std::string(column > target ? column - target : 0, ' ').append(text);
}

std::size_t backticks_end(std::string_view text, std::size_t begin) {
    while (begin < text.size() && text[begin] == '`') {
        ++begin;
    }
    return begin;
}

// A column separator inside a paired code span or after a Markdown escape is literal.
std::vector<std::string_view> cells(std::string_view row) {
    row.remove_prefix(margin(row).bytes);
    const bool open = row.starts_with('|');
    std::size_t start = open ? 1 : 0;
    std::vector<std::string_view> result;
    for (std::size_t position = start; position < row.size(); ++position) {
        if (row[position] == '\\' && position + 1 < row.size()) {
            ++position;
        } else if (row[position] == '`') {
            const auto end = backticks_end(row, position);
            const auto length = end - position;
            position = end - 1;
            for (auto candidate = row.find('`', end); candidate != row.npos;) {
                const auto candidate_end = backticks_end(row, candidate);
                if (candidate_end - candidate == length) {
                    position = candidate_end - 1;
                    break;
                }
                candidate = row.find('`', candidate_end);
            }
        } else if (row[position] == '|') {
            result.push_back(row.substr(start, position - start));
            start = position + 1;
        }
    }
    if (!open && result.empty()) {
        return {};
    }
    if (result.empty() || !trim(row.substr(start)).empty()) {
        result.push_back(row.substr(start));
    }
    return result;
}

struct Column {
    std::string_view alignment;
    std::size_t weight;
};

std::vector<Column> columns(std::string_view line) {
    line = trim(line);
    const bool open = line.starts_with('|');
    const bool close = line.ends_with('|');
    if (open) {
        line.remove_prefix(1);
    }
    if (close && !line.empty()) {
        line.remove_suffix(1);
    }
    std::vector<Column> result;
    while (!line.empty()) {
        auto separator = line.find_first_of("|+");
        auto cell = trim(line.substr(0, separator));
        const auto weight = cell.size();
        const bool left = cell.starts_with(':');
        if (left) {
            cell.remove_prefix(1);
        }
        const bool right = cell.ends_with(':');
        if (right) {
            cell.remove_suffix(1);
        }
        if (cell.empty() || cell.find_first_not_of('-') != cell.npos) {
            return {};
        }
        result.push_back({left ? (right ? "AlignCenter" : "AlignLeft")
                               : (right ? "AlignRight" : "AlignDefault"), weight});
        if (separator == line.npos) {
            break;
        }
        line.remove_prefix(separator + 1);
        if (line.empty()) {
            return {};
        }
    }
    if (result.size() == 1 && !open && !close) {
        return {};
    }
    return result;
}

std::size_t row_width(const std::vector<std::string_view>& row, std::size_t count) {
    std::size_t width = 0;
    for (const auto cell : std::span(row).first(std::min(count, row.size()))) {
        for (unsigned char byte : cell) {
            // Count UTF-8 scalars; a continuation byte has no display width of its own.
            width += (byte & 0xc0) != 0x80;
        }
    }
    return width;
}

std::string ratio(std::size_t weight, std::size_t total) {
    char buffer[32];
    const auto formatted = std::to_chars(buffer, buffer + sizeof(buffer),
                                         static_cast<double>(weight) / static_cast<double>(total));
    return std::string(buffer, formatted.ptr);
}

peachpup::runtime::BlockPtr table_row_template(std::size_t count, const References& references) {
    using namespace peachpup::runtime;
    auto cell = Block::primitive("Render a Markdown table cell",
        {{{"source", Type::text}}, {{"xml", Type::text}}}, [&references](const Signals& in) {
            auto contents = inline_xml(field<std::string>(in, "source"), references);
            auto xml = contents.empty()
                ? "<Cell alignment=\"AlignDefault\" />\n"
                : "<Cell alignment=\"AlignDefault\"><Plain>" + contents + "</Plain></Cell>\n";
            return Signals{{"xml", Value{std::move(xml)}}};
        });
    std::vector<std::string> names;
    std::vector<Element> defaults;
    for (std::size_t column = 0; column < count; ++column) {
        names.push_back("cell-" + std::to_string(column + 1));
        defaults.push_back({names.back(), Value{std::string{}}});
    }
    auto cells = Block::map("Convert the cells in a row", std::move(cell), names);
    auto assemble = xml_assembler(cells->contract.outputs, "<Row>\n", "</Row>\n");
    Graph graph{{{"cells", cells}, {"assemble", assemble}}, {}};
    for (const auto& name : names) {
        graph.connections.push_back({{"", name}, {"cells", name}});
        graph.connections.push_back({{"cells", name}, {"assemble", name}});
    }
    graph.connections.push_back({{"assemble", "xml"}, {"", "xml"}});
    auto row = Block::composite("Render the row", {cells->contract.inputs, assemble->contract.outputs}, std::move(graph));
    return work_template("Convert Markdown table row", "formewright.table-row", std::move(row), std::move(defaults));
}

peachpup::runtime::BlockPtr table_row(const peachpup::runtime::BlockPtr& prototype,
                                     const std::vector<std::string>& row) {
    using namespace peachpup::runtime;
    Signals changes;
    const auto& slots = inspect(*prototype, {"parameters"}).contract.outputs;
    for (std::size_t i = 0; i < row.size(); ++i) {
        changes.emplace(slots.at(i).name, Value{std::string(trim(row[i]))});
    }
    return bind_work(prototype, changes);
}

struct Caption {
    std::string text;
    std::size_t end;
};

std::optional<Caption> caption(std::span<const std::string_view> lines, std::size_t begin) {
    if (begin == lines.size() || margin(lines[begin]).columns > 3) {
        return std::nullopt;
    }
    auto content = trim(lines[begin]);
    std::size_t marker_length = 0;
    if (content.starts_with(':')) {
        marker_length = 1;
    } else if (content.starts_with("Table:") || content.starts_with("table:")) {
        marker_length = 6;
    }
    if (marker_length == 0) {
        return std::nullopt;
    }
    Caption result{std::string(trim(content.substr(marker_length))), begin + 1};
    while (result.end < lines.size() && !trim(lines[result.end]).empty()) {
        result.text += '\n';
        result.text += lines[result.end++];
    }
    return result.text.empty() ? std::nullopt : std::optional{std::move(result)};
}

std::size_t after_blank(std::span<const std::string_view> lines, std::size_t begin) {
    while (begin < lines.size() && trim(lines[begin]).empty()) {
        ++begin;
    }
    return begin;
}

enum class Delimiter { Bullet, Period, OneParen, TwoParens };

struct Marker {
    Delimiter delimiter;
    std::uint64_t start;
    std::size_t indent;
    std::size_t content_column;
    std::size_t content_byte;
};

bool horizontal_rule(std::string_view text, char glyph) {
    std::size_t count = 0;
    for (const char character : text) {
        if (character == glyph) {
            ++count;
        } else if (!horizontal_space(character)) {
            return false;
        }
    }
    return count >= 3;
}

std::optional<Marker> marker(std::string_view line) {
    const auto leading = margin(line);
    if (leading.bytes == line.size()) {
        return std::nullopt;
    }
    auto position = leading.bytes;
    const char first = line[position];
    std::uint64_t number = 0;
    auto delimiter = Delimiter::Bullet;
    if (first == '-' || first == '+' || first == '*') {
        if (first != '+' && horizontal_rule(line.substr(position), first)) {
            return std::nullopt;
        }
        ++position;
    } else {
        const bool parenthesized = first == '(';
        position += parenthesized;
        const auto begin = position;
        while (position < line.size() && line[position] >= '0' && line[position] <= '9') {
            ++position;
        }
        if (begin == position || position == line.size()) {
            return std::nullopt;
        }
        const auto parsed = std::from_chars(line.data() + begin, line.data() + position, number);
        if (parsed.ec != std::errc{} || (parenthesized && line[position] != ')')) {
            return std::nullopt;
        }
        if (line[position] == ')') {
            delimiter = parenthesized ? Delimiter::TwoParens : Delimiter::OneParen;
        } else if (line[position] == '.') {
            delimiter = Delimiter::Period;
        } else {
            return std::nullopt;
        }
        ++position;
    }
    if (position != line.size() && !horizontal_space(line[position])) {
        return std::nullopt;
    }
    const auto marker_end = leading.columns + position - leading.bytes;
    auto content = margin(line, position, marker_end);
    if (content.bytes == line.size()) {
        content.columns = marker_end + 1;
    } else if (content.columns - marker_end > 4) {
        content = {position + 1, advance_column(marker_end, line[position])};
    }
    return Marker{delimiter, number, leading.columns, content.columns, content.bytes};
}

std::string_view delimiter_name(Delimiter delimiter) {
    switch (delimiter) {
    case Delimiter::Period: return "Period";
    case Delimiter::OneParen: return "OneParen";
    case Delimiter::TwoParens: return "TwoParens";
    case Delimiter::Bullet: return {};
    }
    return {};
}

bool sibling(const Marker& first, const Marker& current, const std::optional<Marker>& next) {
    return next && next->indent <= 3 && next->delimiter == first.delimiter &&
           next->indent < current.content_column;
}

void append_line(std::string& item, std::string_view line) {
    item += '\n';
    item += line;
}

} // namespace

bool starts_list(std::string_view line) {
    const auto value = marker(line);
    return value && value->indent <= 3;
}

std::optional<ParsedBlock> table(std::span<const std::string_view> lines) {
    auto label = caption(lines, 0);
    const auto first = label ? after_blank(lines, label->end) : 0;
    if (lines.size() - first < 2 || margin(lines[first]).columns > 3 ||
        margin(lines[first + 1]).columns > 3) {
        return std::nullopt;
    }
    const auto specification = columns(lines[first + 1]);
    if (specification.empty()) {
        return std::nullopt;
    }
    auto heading = cells(lines[first]);
    if (heading.empty()) {
        return std::nullopt;
    }

    const auto count = specification.size();
    const auto total_weight = std::accumulate(specification.begin(), specification.end(),
        std::size_t{0}, [](std::size_t total, const Column& column) { return total + column.weight; });
    auto width = std::max(total_weight, row_width(heading, count));
    std::vector<std::vector<std::string_view>> rows;
    rows.push_back(std::move(heading));
    std::size_t consumed = first + 2;
    while (consumed < lines.size()) {
        auto row = cells(lines[consumed]);
        if (row.empty()) {
            break;
        }
        width = std::max(width, row_width(row, count));
        rows.push_back(std::move(row));
        ++consumed;
    }
    if (!label) {
        label = caption(lines, after_blank(lines, consumed));
        if (label) {
            consumed = label->end;
        }
    }

    constexpr std::size_t reference_columns = 80;
    const bool sized_columns = width + count + 1 > reference_columns;
    using namespace peachpup::runtime;
    std::vector<BlockPtr> column_blocks;
    static const auto column_template = Block::values("Column",
        {{"alignment", Value{std::string{}}}, {"width", Value{std::string{}}}}, "formewright.column");
    for (const auto& column : specification) {
        column_blocks.push_back(column_template->with_values({
            {"alignment", Value{std::string(column.alignment)}},
            {"width", Value{sized_columns ? ratio(column.weight, total_weight) : "0"}}}));
    }
    std::vector<BlockPtr> row_blocks;
    for (const auto& row : rows) {
        std::vector<Element> cells;
        for (std::size_t i = 0; i < count; ++i) {
            auto content = i < row.size() ? trim(row[i]) : std::string_view{};
            cells.push_back({"cell-" + std::to_string(i + 1), Value{std::string(content)}});
        }
        row_blocks.push_back(Block::values("Table row inline slots", std::move(cells)));
    }
    static const auto table_template = Block::values("Table", {
        {"caption", Value{std::string{}}}, {"columns", Value{Block::values("Columns", {})}},
        {"rows", Value{Block::values("Rows", {})}}}, "formewright.table");
    return ParsedBlock{table_template->with_values({
        {"caption", Value{label ? std::move(label->text) : std::string{}}},
        {"columns", Value{draft_children("Columns", std::move(column_blocks))}},
        {"rows", Value{draft_children("Rows", std::move(row_blocks))}}}), consumed};
}

std::string table_xml(const peachpup::runtime::BlockPtr& table, const References& references,
                      const peachpup::runtime::ExecutionContext& execution) {
    using namespace peachpup::runtime;
    const auto& fields = draft_fields(table);
    const auto& caption = field<std::string>(fields, "caption");
    std::string output = "<Table>\n";
    if (caption.empty()) {
        output += "<Caption />\n";
    } else {
        output += "<Caption><Plain>" + inline_xml(caption, references) + "</Plain></Caption>\n";
    }
    output += "<colspecs>\n";
    const auto columns = read_values(field<BlockPtr>(fields, "columns"));
    for (const auto& column : columns) {
        const auto& value = draft_fields(std::get<BlockPtr>(std::get<Value>(column.signal)));
        output += "<ColSpec alignment=\"" + field<std::string>(value, "alignment") +
                  "\" col-width=\"" + field<std::string>(value, "width") + "\" />\n";
    }
    std::vector<std::vector<std::string>> rows;
    for (const auto& row : read_values(field<BlockPtr>(fields, "rows"))) {
        rows.push_back(collected_text(std::get<BlockPtr>(std::get<Value>(row.signal))));
    }
    const auto count = columns.size();
    const auto prototype = table_row_template(count, references);
    auto batch = agent_batch("Convert Markdown table rows", "Allocate Markdown rows and cells",
        [&rows = std::as_const(rows), prototype](const Value& item) {
            const auto index = static_cast<std::size_t>(std::get<std::int64_t>(item));
            return table_row(prototype, rows.at(index));
        });
    std::vector<Element> items{{"header", Value{std::int64_t{0}}}};
    items.reserve(rows.size());
    for (std::size_t i = 1; i < rows.size(); ++i) {
        items.push_back({"row-" + std::to_string(i), Value{static_cast<std::int64_t>(i)}});
    }
    const auto result = execution.evaluate(batch,
        {{"items", Value{Block::values("Table row indices", std::move(items))}}}, {"results"});
    if (const auto* failure = std::get_if<Failure>(&result.at("results"))) {
        throw std::runtime_error(failure->message);
    }
    const auto& collected = std::get<BlockPtr>(std::get<Value>(result.at("results")));
    const auto rendered = collected_text(collected);
    output += "</colspecs>\n<TableHead>\n";
    output += rendered.front();
    output += "</TableHead>\n<TableBody row-head-columns=\"0\">\n<header />\n<body>\n";
    for (const auto& xml : std::span(rendered).subspan(1)) {
        output += xml;
    }
    output += "</body>\n</TableBody>\n<TableFoot />\n</Table>\n";
    return output;
}

std::optional<ParsedBlock> list(std::span<const std::string_view> lines, const NestedParser& parse) {
    if (lines.empty()) {
        return std::nullopt;
    }
    const auto first = marker(lines.front());
    if (!first || first->indent > 3) {
        return std::nullopt;
    }
    std::vector<std::string> items;
    bool loose = false;
    auto current = *first;
    std::size_t consumed = 0;
    while (true) {
        std::string item(lines[consumed++].substr(current.content_byte));
        std::optional<std::size_t> nested;
        while (consumed < lines.size()) {
            if (trim(lines[consumed]).empty()) {
                const auto next_line = after_blank(lines, consumed + 1);
                if (next_line == lines.size()) {
                    break;
                }
                const auto next = marker(lines[next_line]);
                if (sibling(*first, current, next)) {
                    loose = true;
                    consumed = next_line;
                    break;
                }
                const auto next_indent = margin(lines[next_line]).columns;
                if (next_indent < current.content_column) {
                    break;
                }
                loose |= !nested || next_indent < *nested;
                item.append(next_line - consumed, '\n');
                consumed = next_line;
                continue;
            }

            const auto indentation = margin(lines[consumed]).columns;
            const auto next = marker(lines[consumed]);
            if (indentation < current.content_column && next && indentation <= 3) {
                break;
            }
            if (next && indentation >= current.content_column) {
                nested = std::min(nested.value_or(indentation), indentation);
            } else if (nested && indentation < *nested) {
                nested.reset();
            }
            append_line(item, remove_margin(lines[consumed], current.content_column));
            ++consumed;
        }
        items.push_back(std::move(item));
        if (consumed == lines.size()) {
            break;
        }
        const auto next = marker(lines[consumed]);
        if (!sibling(*first, current, next)) {
            break;
        }
        current = *next;
    }

    using namespace peachpup::runtime;
    std::vector<BlockPtr> item_blocks;
    for (const auto& item : items) {
        item_blocks.push_back(parse(item, !loose));
    }
    auto list_template = [](std::string name, std::string type) {
        return Block::values(std::move(name), {{"start", Value{std::string{}}},
            {"delimiter", Value{std::string{}}}, {"items", Value{Block::values("List items", {})}}},
            std::move(type));
    };
    static const auto bullet = list_template("Bullet list", "formewright.bullet-list");
    static const auto ordered = list_template("Ordered list", "formewright.ordered-list");
    const auto& prototype = first->delimiter == Delimiter::Bullet ? bullet : ordered;
    return ParsedBlock{prototype->with_values({
        {"start", Value{std::to_string(first->start)}},
        {"delimiter", Value{std::string(delimiter_name(first->delimiter))}},
        {"items", Value{draft_children("List items", std::move(item_blocks))}}}), consumed};
}

} // namespace formewright::markdown
