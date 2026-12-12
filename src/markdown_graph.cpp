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
    if (key == "markdown.normalize") {
        return text_transform("Validate UTF-8 and normalize line endings",
            "source", "normalized", normalize_source);
    }
    if (key == "markdown.split") {
        return Block::primitive("Split YAML front matter from Markdown",
            {{{"source", Type::text}}, {{"metadata", Type::text}, {"body", Type::text}}},
            [](const Signals& in) {
                auto [metadata, body] = front_matter(text(in, "source"));
                return Signals{{"metadata", Value{std::string(metadata)}},
                               {"body", Value{std::string(body)}}};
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
