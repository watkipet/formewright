// SPDX-License-Identifier: Apache-2.0
#include "markdown_graph.hpp"
#include "markdown_syntax.hpp"

namespace formewright::markdown {
using namespace peachpup::runtime;

namespace {
const std::string& text(const Signals& signal, const char* port) {
    return std::get<std::string>(std::get<Value>(signal.at(port)));
}

BlockPtr text_transform(std::string name, const char* input, const char* output,
                   std::string (*function)(std::string_view)) {
    return Block::primitive(std::move(name), {{{input, Type::text}}, {{output, Type::text}}},
        [=](const Signals& signals) {
            return Signals{{output, Value{function(text(signals, input))}}};
        });
}
} // namespace

const DraftFields& draft_fields(const BlockPtr& record) {
    if (auto fields = record->stored_values()) {
        return *fields;
    }
    throw std::invalid_argument("expected a Markdown draft record");
}

BlockPtr draft_children(std::string name, std::vector<BlockPtr> children) {
    std::vector<Element> entries;
    entries.reserve(children.size());
    for (auto& child : children) {
        entries.push_back({"item-" + std::to_string(entries.size() + 1), Value{std::move(child)}});
    }
    return Block::values(std::move(name), std::move(entries));
}

BlockPtr xml_group(std::string name, std::vector<Child> fragments,
                   std::string prefix, std::string suffix) {
    Graph graph{std::move(fragments), {}};
    std::vector<Port> inputs;
    for (const auto& child : graph.children) {
        inputs.push_back({child.name, Type::text});
        graph.connections.push_back({{child.name, "xml"}, {"assemble", child.name}});
    }
    const Contract contract{inputs, {{"xml", Type::text}}};
    auto assemble = Block::primitive("Concatenate XML fragments", contract,
        [inputs = std::move(inputs), prefix = std::move(prefix), suffix = std::move(suffix)](const Signals& in) {
            auto xml = prefix;
            for (const auto& input : inputs) {
                xml += std::get<std::string>(std::get<Value>(in.at(input.name)));
            }
            xml += suffix;
            return Signals{{"xml", Value{std::move(xml)}}};
        });
    graph.children.push_back({"assemble", std::move(assemble)});
    graph.connections.push_back({{"assemble", "xml"}, {"", "xml"}});
    return Block::composite(std::move(name), {{}, {{"xml", Type::text}}}, std::move(graph));
}

BlockPtr ast_graph() {
    const auto normalize = text_transform("Validate UTF-8 and normalize line endings",
        "source", "normalized", normalize_source);
    const auto split = Block::primitive("Split YAML front matter from Markdown",
        {{{"source", Type::text}}, {{"metadata", Type::text}, {"body", Type::text}}},
        [](const Signals& in) {
            auto [metadata, body] = front_matter(text(in, "source"));
            return Signals{{"metadata", Value{std::string(metadata)}},
                           {"body", Value{std::string(body)}}};
        });
    const auto metadata = metadata_block();
    const auto body = body_block();
    const auto assemble = Block::primitive("Assemble the Pandoc XML document",
        {{{"entries", Type::text}, {"blocks", Type::text}}, {{"xml", Type::text}}},
        [](const Signals& in) {
            auto xml = "<?xml version='1.0' encoding='UTF-8'?>\n"
                       "<Pandoc api-version=\"1,23,1,2\">\n<meta>\n" + text(in, "entries") +
                       "</meta>\n<blocks>\n" + text(in, "blocks") + "</blocks>\n</Pandoc>\n";
            return Signals{{"xml", Value{std::move(xml)}}};
        });
    return Block::composite("Markdown to Pandoc XML AST",
        {{{"source", Type::text}}, {{"xml", Type::text}, {"draft", Type::block}}},
        {{{"normalize", normalize}, {"front-matter", split}, {"metadata", metadata},
          {"body", body}, {"assemble", assemble}},
         {{{"", "source"}, {"normalize", "source"}},
          {{"normalize", "normalized"}, {"front-matter", "source"}},
          {{"front-matter", "metadata"}, {"metadata", "source"}},
          {{"front-matter", "body"}, {"body", "source"}},
          {{"metadata", "entries"}, {"assemble", "entries"}},
          {{"body", "blocks"}, {"assemble", "blocks"}},
          {{"body", "draft"}, {"", "draft"}},
          {{"assemble", "xml"}, {"", "xml"}}}});
}

} // namespace formewright::markdown
