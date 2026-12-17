// SPDX-License-Identifier: Apache-2.0
#include "markdown_graph.hpp"
#include "markdown_syntax.hpp"
#include "agent_batch.hpp"

namespace formewright::markdown {
using namespace peachpup::runtime;

namespace {
const std::string& text(const Signals& signal, const char* port) {
    return std::get<std::string>(std::get<Value>(signal.at(port)));
}

std::span<const Child> line_children(const BlockPtr& lines) {
    if (!lines || !lines->graph || !lines->stored_values()) {
        throw std::invalid_argument("expected an ordered Markdown line collection");
    }
    return lines->graph->children;
}

const std::string& line_bytes(const BlockPtr& line) {
    return field<std::string>(draft_fields(line), "bytes");
}

BlockPtr line_collection(std::string name, std::span<const Child> children) {
    return Block::values_from_children(std::move(name), {children.begin(), children.end()});
}

std::string_view line_text(const BlockPtr& line) {
    std::string_view text = line_bytes(line);
    if (text.ends_with('\n')) {
        text.remove_suffix(1);
    }
    return text;
}

bool request_line(std::vector<Child>& lines, BlockPtr& cursor, const BlockPtr& next,
                  const ExecutionContext& execution) {
    const auto outputs = execution.evaluate(next, {{"enumerable", Value{cursor}}});
    const auto& result = outputs.at("result");
    if (const auto* failure = std::get_if<Failure>(&result)) {
        throw std::runtime_error(failure->block + ": " + failure->message);
    }
    const auto& fields = draft_fields(std::get<BlockPtr>(std::get<Value>(result)));
    if (field<bool>(fields, "done")) {
        return false;
    }
    lines.push_back({"line-" + std::to_string(lines.size() + 1), field<BlockPtr>(fields, "item")});
    cursor = field<BlockPtr>(fields, "next");
    return true;
}

BlockPtr body_input(BlockPtr prefix, BlockPtr cursor, bool done) {
    return Block::values("Markdown body input",
        {{"prefix", Value{std::move(prefix)}}, {"cursor", Value{std::move(cursor)}}, {"done", Value{done}}});
}

Signals scan_front_matter(BlockPtr cursor, const BlockPtr& next, const ExecutionContext& execution) {
    std::vector<Child> prefix;
    bool more = request_line(prefix, cursor, next, execution);
    bool present = false;
    if (more && line_text(prefix.front().block) == "---") {
        while ((more = request_line(prefix, cursor, next, execution))) {
            const auto line = line_text(prefix.back().block);
            if (!trim(line).empty() && !trim(line).starts_with('#')) {
                present = line == "---" || line == "..." || line.find(':') != line.npos;
                break;
            }
        }
    }
    if (present) {
        while (line_text(prefix.back().block) != "---" && line_text(prefix.back().block) != "...") {
            if (!request_line(prefix, cursor, next, execution)) {
                throw std::runtime_error("Markdown front matter is missing its closing delimiter");
            }
        }
    }
    return {{"present", Value{present}},
            {"prefix", Value{Block::values_from_children("Markdown prefix lines", std::move(prefix))}},
            {"cursor", Value{std::move(cursor)}}, {"done", Value{!more}}};
}
} // namespace

std::vector<std::string_view> line_texts(const BlockPtr& lines) {
    const auto children = line_children(lines);
    std::vector<std::string_view> texts;
    texts.reserve(children.size());
    for (const auto& child : children) {
        texts.push_back(line_text(child.block));
    }
    return texts;
}

const DraftFields& draft_fields(const BlockPtr& record) {
    if (auto fields = record->stored_values()) {
        return *fields;
    }
    throw std::invalid_argument("expected a Markdown draft record");
}

BlockPtr DraftFactories::make(const char* kind, const Signals& properties) const {
    return instantiate(field<BlockPtr>(draft_fields(definitions), kind), properties, execution);
}

BlockPtr draft_children(std::string name, std::vector<BlockPtr> children) {
    std::vector<Element> entries;
    entries.reserve(children.size());
    for (auto& child : children) {
        entries.push_back({"item-" + std::to_string(entries.size() + 1), Value{std::move(child)}});
    }
    return Block::values(std::move(name), std::move(entries));
}

BlockPtr xml_assembler(std::vector<Port> inputs, std::string prefix, std::string suffix) {
    const Contract contract{inputs, {{"xml", Type::text}}};
    return Block::primitive("Concatenate XML fragments", contract,
        [inputs = std::move(inputs), prefix = std::move(prefix), suffix = std::move(suffix)](const Signals& in) {
            auto xml = prefix;
            for (const auto& input : inputs) {
                xml += std::get<std::string>(std::get<Value>(in.at(input.name)));
            }
            xml += suffix;
            return Signals{{"xml", Value{std::move(xml)}}};
        });
}

BlockPtr xml_group(std::string name, std::vector<Child> fragments,
                   std::string prefix, std::string suffix) {
    Graph graph{std::move(fragments), {}};
    std::vector<Port> inputs;
    for (const auto& child : graph.children) {
        inputs.push_back({child.name, Type::text});
        graph.connections.push_back({{child.name, "xml"}, {"assemble", child.name}});
    }
    auto assemble = xml_assembler(std::move(inputs), std::move(prefix), std::move(suffix));
    graph.children.push_back({"assemble", std::move(assemble)});
    graph.connections.push_back({{"assemble", "xml"}, {"", "xml"}});
    return Block::composite(std::move(name), {{}, {{"xml", Type::text}}}, std::move(graph));
}

BlockPtr markdown_node(std::string_view key) {
    if (key.starts_with("markdown.metadata.")) {
        return metadata_node(key);
    }
    if (key.starts_with("markdown.body.")) {
        return body_node(key);
    }
    if (key == "markdown.collect-lines") {
        return Block::primitive("Read ordered lines from the enumerable",
            {{{"body", Type::block}, {"next", Type::block}}, {{"lines", Type::block}}},
            [](const Signals& in, const ExecutionContext& execution) {
                const auto& body = draft_fields(field<BlockPtr>(in, "body"));
                auto cursor = field<BlockPtr>(body, "cursor");
                const auto& next = field<BlockPtr>(in, "next");
                const auto prefix = line_children(field<BlockPtr>(body, "prefix"));
                std::vector<Child> lines(prefix.begin(), prefix.end());
                if (!field<bool>(body, "done")) {
                    while (request_line(lines, cursor, next, execution)) {
                    }
                }
                return Signals{{"lines", Value{Block::values_from_children("Normalized Markdown lines", std::move(lines))}}};
            });
    }
    if (key == "markdown.normalize-line") {
        return Block::primitive("Validate UTF-8 and normalize one line ending",
            {{{"line", Type::block, "formewright.markdown-line"}, {"first", Type::boolean}}, {{"bytes", Type::text}}},
            [](const Signals& in) {
                return Signals{{"bytes", Value{normalize_line(line_bytes(field<BlockPtr>(in, "line")),
                                                              field<bool>(in, "first"))}}};
            });
    }
    if (key == "markdown.front-matter.detect") {
        return Block::primitive("Find the YAML front matter boundary",
            {{{"enumerable", Type::block, "peachpup.enumerable"}, {"next", Type::block}},
             {{"present", Type::boolean}, {"prefix", Type::block},
              {"cursor", Type::block, "peachpup.enumerable"}, {"done", Type::boolean}}},
            [](const Signals& in, const ExecutionContext& execution) {
                return scan_front_matter(field<BlockPtr>(in, "enumerable"), field<BlockPtr>(in, "next"), execution);
            });
    }
    if (key == "markdown.front-matter.partition") {
        return Block::primitive("Emit front matter and the body cursor",
            {{{"prefix", Type::block}, {"cursor", Type::block, "peachpup.enumerable"}, {"done", Type::boolean}},
             {{"metadata", Type::block}, {"body", Type::block}}},
            [](const Signals& in) {
                const auto prefix = line_children(field<BlockPtr>(in, "prefix"));
                if (prefix.size() < 2) {
                    throw std::invalid_argument("front matter requires two delimiters");
                }
                return Signals{{"metadata", Value{line_collection("Markdown metadata lines",
                                                                 prefix.subspan(1, prefix.size() - 2))}},
                               {"body", Value{body_input(line_collection("Empty body prefix", {}),
                                                         field<BlockPtr>(in, "cursor"), field<bool>(in, "done"))}}};
            });
    }
    if (key == "markdown.front-matter.body") {
        return Block::primitive("Preserve the prefix for body parsing",
            {{{"prefix", Type::block}, {"cursor", Type::block, "peachpup.enumerable"}, {"done", Type::boolean}},
             {{"body", Type::block}}},
            [](const Signals& in) {
                return Signals{{"body", Value{body_input(field<BlockPtr>(in, "prefix"),
                                                         field<BlockPtr>(in, "cursor"), field<bool>(in, "done"))}}};
            });
    }
    if (key == "markdown.assemble") {
        return Block::primitive("Assemble the Pandoc XML document",
            {{{"entries", Type::text}, {"blocks", Type::text}}, {{"xml", Type::text}}},
            [](const Signals& in) {
                auto xml = "<?xml version='1.0' encoding='UTF-8'?>\n"
                           "<Pandoc api-version=\"1,23,1,2\">\n<meta>\n" + text(in, "entries") +
                           "</meta>\n<blocks>\n" + text(in, "blocks") + "</blocks>\n</Pandoc>\n";
                return Signals{{"xml", Value{std::move(xml)}}};
            });
    }
    return {};
}

} // namespace formewright::markdown
