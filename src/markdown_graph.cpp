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
    const auto metadata = text_transform("Read publication metadata",
        "source", "entries", metadata_xml);
    const auto body = text_transform("Read Markdown blocks and inlines",
        "source", "blocks", body_xml);
    const auto assemble = Block::primitive("Assemble the Pandoc XML document",
        {{{"entries", Type::text}, {"blocks", Type::text}}, {{"xml", Type::text}}},
        [](const Signals& in) {
            auto xml = "<?xml version='1.0' encoding='UTF-8'?>\n"
                       "<Pandoc api-version=\"1,23,1,2\">\n<meta>\n" + text(in, "entries") +
                       "</meta>\n<blocks>\n" + text(in, "blocks") + "</blocks>\n</Pandoc>\n";
            return Signals{{"xml", Value{std::move(xml)}}};
        });
    return Block::composite("Markdown to Pandoc XML AST",
        {{{"source", Type::text}}, {{"xml", Type::text}}},
        {{{"normalize", normalize}, {"front-matter", split}, {"metadata", metadata},
          {"body", body}, {"assemble", assemble}},
         {{{"", "source"}, {"normalize", "source"}},
          {{"normalize", "normalized"}, {"front-matter", "source"}},
          {{"front-matter", "metadata"}, {"metadata", "source"}},
          {{"front-matter", "body"}, {"body", "source"}},
          {{"metadata", "entries"}, {"assemble", "entries"}},
          {{"body", "blocks"}, {"assemble", "blocks"}},
          {{"assemble", "xml"}, {"", "xml"}}}});
}

} // namespace formewright::markdown
