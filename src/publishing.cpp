// SPDX-License-Identifier: Apache-2.0
#include "publishing.hpp"
#include "markdown_graph.hpp"
#include "agent_batch.hpp"
#include "process.hpp"
#include "tools.hpp"

#include <algorithm>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace fs = std::filesystem;
using namespace peachpup::runtime;

namespace {
using Paths = std::map<std::string, std::string, std::less<>>;
using Task = std::function<void(const Paths&, const fs::path&)>;

fs::path path_from_utf8(std::string_view path) {
    return fs::path(std::u8string(path.begin(), path.end()));
}

std::string utf8(const fs::path& path) {
    auto text = path.generic_u8string();
    return {text.begin(), text.end()};
}

void write_file(const fs::path& path, const std::string& contents) {
    std::ofstream file(path, std::ios::binary);
    file << contents;
    file.close();
    if (!file) {
        throw std::runtime_error("cannot write " + utf8(path));
    }
}

std::string file_uri(const fs::path& path) {
    std::string uri = "file://";
    const auto name = utf8(fs::absolute(path));
    if (!name.starts_with('/')) {
        uri += '/';
    }
    constexpr std::string_view hex = "0123456789ABCDEF";
    for (unsigned char c : name) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '/' || c == ':' ||
            c == '.' || c == '-' || c == '_') {
            uri += static_cast<char>(c);
        } else {
            uri += '%';
            uri += hex[c >> 4];
            uri += hex[c & 15];
        }
    }
    return uri;
}

std::vector<Port> text_ports(std::initializer_list<const char*> names) {
    std::vector<Port> result;
    for (auto name : names) {
        result.push_back({name, Type::text});
    }
    return result;
}

BlockPtr stage(std::string name, std::vector<Port> inputs, std::string output,
               fs::path product, Task task) {
    return Block::primitive(std::move(name), {std::move(inputs), {{output, Type::text}}},
        [output, product, task = std::move(task)](const Signals& signals) {
            Paths paths;
            for (const auto& [port, signal] : signals) {
                paths.emplace(port, std::get<std::string>(std::get<Value>(signal)));
            }
            task(paths, product);
            if (!fs::exists(product)) {
                throw std::runtime_error("stage did not produce " + utf8(product));
            }
            return Signals{{output, Value{utf8(product)}}};
        });
}

BlockPtr read_markdown_lines(const std::string& path) {
    std::ifstream file(path_from_utf8(path), std::ios::binary);
    if (!file) {
        throw std::runtime_error("cannot open " + path);
    }
    Contract contract;
    Graph graph;
    auto allocate = [&](std::string bytes) {
        auto name = "line-" + std::to_string(graph.children.size() + 1);
        auto line = Block::primitive("Markdown source line", {{}, {{"bytes", Type::text}}},
            [bytes = std::move(bytes)](const Signals&) {
                return Signals{{"bytes", Value{bytes}}};
            });
        contract.outputs.push_back({name, Type::text});
        graph.children.push_back({name, std::move(line)});
        graph.connections.push_back({{name, "bytes"}, {"", name}});
    };
    std::string line;
    for (char byte; file.get(byte);) {
        line += byte;
        if (byte == '\r' && file.peek() == '\n') {
            line += static_cast<char>(file.get());
        }
        if (byte == '\r' || byte == '\n') {
            allocate(std::exchange(line, {}));
        }
    }
    if (file.bad() || !file.eof()) {
        throw std::runtime_error("cannot read " + path);
    }
    if (!line.empty()) {
        allocate(std::move(line));
    }
    return Block::composite("Markdown source lines", std::move(contract), std::move(graph));
}

BlockPtr markdown_source_block() {
    auto allocate = Block::primitive("Read and allocate Markdown lines",
        {{{"markdown", Type::text}}, {{"lines", Type::block}}}, [](const Signals& in) {
            const auto& path = std::get<std::string>(std::get<Value>(in.at("markdown")));
            return Signals{{"lines", Value{read_markdown_lines(path)}}};
        });
    auto assemble = Block::primitive("Assemble source bytes in line order",
        {{{"lines", Type::block}}, {{"source", Type::text}}}, [](const Signals& in) {
            const auto& lines = std::get<BlockPtr>(std::get<Value>(in.at("lines")));
            std::string source;
            for (const auto& line : formewright::collected_text(lines)) {
                source += line;
            }
            return Signals{{"source", Value{std::move(source)}}};
        });
    return Block::composite("Read Markdown source file",
        {{{"markdown", Type::text}}, {{"source", Type::text}, {"lines", Type::block}}},
        {{{"allocate", allocate}, {"assemble", assemble}},
         {{{"", "markdown"}, {"allocate", "markdown"}}, {{"allocate", "lines"}, {"assemble", "lines"}},
          {{"allocate", "lines"}, {"", "lines"}}, {{"assemble", "source"}, {"", "source"}}}});
}

void saxon(const std::string& input, const char* stylesheet, const fs::path& output,
           const std::vector<std::string>& parameters = {}) {
    std::vector<std::string> args{tools::java, "-jar", tools::saxon,
        "-dtd:off", "-expand:off", "-s:" + input,
        "-xsl:" + utf8(path_from_utf8(tools::transforms) / stylesheet), "-o:" + utf8(output)};
    args.insert(args.end(), parameters.begin(), parameters.end());
    run_process(args);
}

BlockPtr asset_graph(const fs::path& work) {
    const auto out = work / "assets";
    auto discover = Block::primitive("Discover checked-in SVG assets",
        {{{"assets", Type::text}}, {{"items", Type::block}}}, [out](const Signals& in) {
            const auto source = path_from_utf8(std::get<std::string>(std::get<Value>(in.at("assets"))));
            fs::create_directory(out);
            std::vector<Element> items;
            for (const auto& item : fs::directory_iterator(source)) {
                if (item.symlink_status().type() == fs::file_type::regular &&
                    item.path().extension() == ".svg") {
                    items.push_back({utf8(item.path().filename()), Value{utf8(item.path())}});
                }
            }
            std::ranges::sort(items, {}, &Element::name);
            return Signals{{"items", Value{Block::values("SVG asset paths", std::move(items))}}};
        });
    auto batch = formewright::agent_batch("Copy SVG assets", "Create an SVG copy block",
        [out](const Value& item) {
            const auto source = path_from_utf8(std::get<std::string>(item));
            const auto target = out / source.filename();
            return Block::primitive("Copy one SVG asset", {{}, {{"asset", Type::text}}},
                [source, target](const Signals&) {
                    fs::copy_file(source, target);
                    return Signals{{"asset", Value{utf8(target)}}};
                });
        });
    auto finish = Block::primitive("Verify asset copies and export their graph",
        {{{"results", Type::block}, {"graph", Type::block}}, {{"assets", Type::text}}},
        [out](const Signals& in) {
            const auto& results = std::get<BlockPtr>(std::get<Value>(in.at("results")));
            if (!formewright::collected_text(results).empty()) {
                const auto& graph = *std::get<BlockPtr>(std::get<Value>(in.at("graph")));
                write_file(out.parent_path() / "asset-copy.mmd", mermaid(graph));
            }
            return Signals{{"assets", Value{utf8(out)}}};
        });
    return Block::composite("Stage checked-in SVG assets",
        {{{"assets", Type::text}}, {{"assets", Type::text}}},
        {{{"discover", discover}, {"batch", batch}, {"finish", finish}},
         {{{"", "assets"}, {"discover", "assets"}}, {{"discover", "items"}, {"batch", "items"}},
          {{"batch", "results"}, {"finish", "results"}}, {{"batch", "graph"}, {"finish", "graph"}},
          {{"finish", "assets"}, {"", "assets"}}}});
}

BlockPtr source_graph(const fs::path& work, MarkdownReader reader) {
    auto parse = markdown_file_block(work / "pandoc.xml", reader);
    auto assets = asset_graph(work);
    auto diagrams = stage("Extract Mermaid source from the AST", text_ports({"ast"}),
        "sources", work / "mermaid", [](const Paths& in, const fs::path& out) {
            fs::create_directory(out);
            saxon(in.at("ast"), "mermaid-sources.xsl", out / "sources.xml");
        });
    auto render_diagrams = stage("Render missing Mermaid diagrams", text_ports({"assets", "sources"}),
        "rendered", work / "mermaid" / "rendered", [](const Paths& in, const fs::path& out) {
            std::vector<fs::path> sources;
            const auto source_dir = path_from_utf8(in.at("sources"));
            const auto asset_dir = path_from_utf8(in.at("assets"));
            fs::create_directory(out);
            for (const auto& item : fs::directory_iterator(source_dir)) {
                if (item.path().extension() == ".mmd") {
                    sources.push_back(item.path());
                }
            }
            std::ranges::sort(sources);
            const auto config = source_dir / "render.json";
            for (const auto& source : sources) {
                auto svg = source.filename();
                svg.replace_extension(".svg");
                if (fs::exists(asset_dir / svg)) {
                    continue;
                }
                if (std::string_view(tools::mermaid_node).empty()) {
                    throw std::runtime_error("provide assets/" + utf8(svg.filename()) +
                                             " or configure the Mermaid CLI");
                }
                if (!fs::exists(config)) {
                    write_file(config, R"({"htmlLabels":false,"deterministicIds":true,"deterministicIDSeed":"formewright","fontFamily":"sans-serif"})");
                }
                run_process({tools::mermaid_node, tools::mermaid_js, "-i", utf8(source),
                             "-o", utf8(out / svg), "-c", utf8(config)});
                if (!fs::is_regular_file(out / svg)) {
                    throw std::runtime_error("Mermaid CLI did not produce " + utf8(svg));
                }
            }
        });
    auto print_diagrams = stage("Prepare generated SVG for both PDF renderers",
        text_ports({"assets", "rendered"}), "assets", work / "assets",
        [](const Paths& in, const fs::path&) {
            const auto rendered = path_from_utf8(in.at("rendered"));
            const auto assets = path_from_utf8(in.at("assets"));
            std::vector<fs::path> generated;
            for (const auto& svg : fs::directory_iterator(rendered)) {
                if (svg.path().extension() == ".svg") {
                    generated.push_back(svg.path());
                }
            }
            if (generated.empty()) {
                return;
            }
            std::ranges::sort(generated);
            std::vector<std::string> inline_styles{tools::mermaid_node, tools::svg_styles,
                                                  tools::mermaid_js};
            for (const auto& svg : generated) {
                inline_styles.push_back(utf8(svg));
            }
            run_process(inline_styles);
            for (const auto& svg : generated) {
                const auto staged = svg.parent_path() / (utf8(svg.stem()) + ".styles.xml");
                saxon(utf8(staged), "print-svg.xsl", assets / svg.filename());
                fs::remove(staged);
            }
        });
    auto normalize = stage("Resolve IDs, references, geometry and assets",
        text_ports({"ast", "assets", "layout", "style"}), "document",
        work / "publication.xml", [](const Paths& in, const fs::path& out) {
            saxon(in.at("ast"), "normalize.xsl", out,
                  {"asset-uri=" + file_uri(path_from_utf8(in.at("assets"))) + "/",
                   "layout-uri=" + file_uri(path_from_utf8(in.at("layout"))),
                   "style-uri=" + file_uri(path_from_utf8(in.at("style")))});
        });
    return Block::composite("Shared publication preparation",
        {text_ports({"markdown", "assets", "layout", "style"}), text_ports({"document"})},
        {{{"parse", parse}, {"stage-assets", assets}, {"extract-diagrams", diagrams},
          {"render-diagrams", render_diagrams}, {"print-diagrams", print_diagrams},
          {"normalize", normalize}},
         {{{"", "markdown"}, {"parse", "markdown"}}, {{"", "assets"}, {"stage-assets", "assets"}},
          {{"parse", "ast"}, {"extract-diagrams", "ast"}},
          {{"extract-diagrams", "sources"}, {"render-diagrams", "sources"}},
          {{"stage-assets", "assets"}, {"render-diagrams", "assets"}},
          {{"stage-assets", "assets"}, {"print-diagrams", "assets"}},
          {{"render-diagrams", "rendered"}, {"print-diagrams", "rendered"}},
          {{"parse", "ast"}, {"normalize", "ast"}}, {{"print-diagrams", "assets"}, {"normalize", "assets"}},
          {{"", "layout"}, {"normalize", "layout"}}, {{"", "style"}, {"normalize", "style"}},
          {{"normalize", "document"}, {"", "document"}}}});
}

BlockPtr html_graph(const fs::path& work) {
    auto css = stage("Generate CSS", text_ports({"style"}), "css", work / "style.css",
        [](const Paths& in, const fs::path& out) { saxon(in.at("style"), "css.xsl", out); });
    auto html = stage("Render HTML", text_ports({"document", "css"}), "html",
        work / "index.html", [](const Paths& in, const fs::path& out) {
            run_process({tools::pandoc, "--from=xml", "--to=html5", "--standalone",
                "--css=" + utf8(path_from_utf8(in.at("css")).filename()), "--output=" + utf8(out),
                in.at("document")});
        });
    return Block::composite("HTML output",
        {text_ports({"document", "style"}), text_ports({"html"})},
        {{{"css", css}, {"html", html}},
         {{{"", "style"}, {"css", "style"}}, {{"", "document"}, {"html", "document"}},
          {{"css", "css"}, {"html", "css"}}, {{"html", "html"}, {"", "html"}}}});
}

BlockPtr pdf_renderer(const fs::path& work, const char* filename) {
    return stage("Render XSL-FO with Apache FOP", text_ports({"fo"}), "pdf",
        work / filename, [](const Paths& in, const fs::path& out) {
            const fs::path home = path_from_utf8(tools::fop);
#ifdef _WIN32
            constexpr char separator = ';';
#else
            constexpr char separator = ':';
#endif
            const auto classpath = utf8(home / "build" / "*") + separator + utf8(home / "lib" / "*");
            run_process({tools::java, "-Djava.awt.headless=true", "-Duser.timezone=UTC",
                         "-Duser.language=en", "-Duser.country=US", "-cp", classpath,
                         tools::fop_renderer, in.at("fo"), utf8(out)});
        });
}

BlockPtr direct_graph(const fs::path& work) {
    auto to_fo = stage("Map publication AST directly to XSL-FO",
        text_ports({"document", "style", "layout"}), "fo", work / "direct.fo",
        [](const Paths& in, const fs::path& out) {
            saxon(in.at("document"), "direct-fo.xsl", out,
                  {"style-uri=" + file_uri(path_from_utf8(in.at("style"))),
                   "layout-uri=" + file_uri(path_from_utf8(in.at("layout")))});
        });
    return Block::composite("Direct PDF output",
        {text_ports({"document", "style", "layout"}), text_ports({"pdf"})},
        {{{"to-fo", to_fo}, {"render", pdf_renderer(work, "direct.pdf")}},
         {{{"", "document"}, {"to-fo", "document"}}, {{"", "style"}, {"to-fo", "style"}},
          {{"", "layout"}, {"to-fo", "layout"}}, {{"to-fo", "fo"}, {"render", "fo"}},
          {{"render", "pdf"}, {"", "pdf"}}}});
}

BlockPtr docbook_graph(const fs::path& work) {
    auto to_docbook = stage("Generate DocBook 5", text_ports({"document"}), "docbook",
        work / "docbook-pandoc.xml", [](const Paths& in, const fs::path& out) {
            run_process({tools::pandoc, "--from=xml", "--to=docbook5", "--standalone",
                         "--top-level-division=section", "--output=" + utf8(out), in.at("document")});
        });
    auto validate = stage("Restore figure IDs and validate DocBook links",
        text_ports({"docbook", "document"}), "docbook", work / "docbook.xml",
        [](const Paths& in, const fs::path& out) {
            saxon(in.at("docbook"), "docbook-identifiers.xsl", out,
                  {"publication-uri=" + file_uri(path_from_utf8(in.at("document")))});
        });
    auto to_fo = stage("Apply DocBook XSL stylesheets", text_ports({"docbook", "style", "layout"}),
        "fo", work / "docbook.fo", [](const Paths& in, const fs::path& out) {
            saxon(in.at("docbook"), "docbook-parameters.xsl", out.parent_path() / "docbook-params.xsl",
                  {"style-uri=" + file_uri(path_from_utf8(in.at("style"))),
                   "layout-uri=" + file_uri(path_from_utf8(in.at("layout"))),
                   "docbook-uri=" + file_uri(path_from_utf8(tools::docbook_fo))});
            run_process({tools::xsltproc, "--nonet", "--output", utf8(out),
                utf8(out.parent_path() / "docbook-params.xsl"), in.at("docbook")});
        });
    return Block::composite("DocBook PDF output",
        {text_ports({"document", "style", "layout"}), text_ports({"pdf"})},
        {{{"to-docbook", to_docbook}, {"validate", validate}, {"to-fo", to_fo},
          {"render", pdf_renderer(work, "docbook.pdf")}},
         {{{"", "document"}, {"to-docbook", "document"}}, {{"", "document"}, {"validate", "document"}},
          {{"to-docbook", "docbook"}, {"validate", "docbook"}}, {{"validate", "docbook"}, {"to-fo", "docbook"}},
          {{"", "style"}, {"to-fo", "style"}}, {{"", "layout"}, {"to-fo", "layout"}},
          {{"to-fo", "fo"}, {"render", "fo"}}, {{"render", "pdf"}, {"", "pdf"}}}});
}

BlockPtr verification_graph(const fs::path& work) {
    auto extract = [&](const char* name) {
        return stage("Extract PDF text", text_ports({"pdf"}), "text", work / name,
            [](const Paths& in, const fs::path& out) {
                run_process({tools::pdf_text, "-nopgbrk", in.at("pdf"), utf8(out)});
            });
    };
    auto normalize = Block::primitive("Normalize extraction whitespace",
        {text_ports({"text"}), text_ports({"normalized"})}, [](const Signals& in) {
            const auto& path = std::get<std::string>(std::get<Value>(in.at("text")));
            std::ifstream file(path_from_utf8(path), std::ios::binary);
            if (!file) {
                throw std::runtime_error("cannot read " + path);
            }
            std::string text;
            bool separator = false;
            for (char c; file.get(c);) {
                if (std::string_view(" \r\n\t\f\v").find(c) != std::string_view::npos) {
                    separator = !text.empty();
                    continue;
                }
                if (separator) {
                    text += ' ';
                    separator = false;
                }
                text += c;
            }
            if (file.bad()) {
                throw std::runtime_error("cannot finish reading " + path);
            }
            return Signals{{"normalized", Value{std::move(text)}}};
        });
    auto compare = stage("Compare normalized text", text_ports({"direct", "docbook"}), "report",
        work / "verification.txt", [](const Paths& in, const fs::path& out) {
            const auto& direct = in.at("direct");
            const auto& docbook = in.at("docbook");
            if (direct.empty() || direct != docbook) {
                const auto difference = std::mismatch(direct.begin(), direct.end(),
                                                      docbook.begin(), docbook.end());
                const auto offset = static_cast<std::size_t>(difference.first - direct.begin());
                throw std::runtime_error("PDF text differs at normalized byte " +
                    std::to_string(offset) + " (direct: " + direct.substr(offset, 40) +
                    "; DocBook: " + docbook.substr(offset, 40) + ")");
            }
            write_file(out, "The direct and DocBook PDF paths contain the same normalized text.\n");
        });
    return Block::composite("Verify PDF parity",
        {text_ports({"direct", "docbook"}), text_ports({"report"})},
        {{{"direct-text", extract("direct.txt")}, {"docbook-text", extract("docbook.txt")},
          {"normalize-direct", normalize}, {"normalize-docbook", normalize},
          {"compare", compare}},
         {{{"", "direct"}, {"direct-text", "pdf"}}, {{"", "docbook"}, {"docbook-text", "pdf"}},
          {{"direct-text", "text"}, {"normalize-direct", "text"}},
          {{"docbook-text", "text"}, {"normalize-docbook", "text"}},
          {{"normalize-direct", "normalized"}, {"compare", "direct"}},
          {{"normalize-docbook", "normalized"}, {"compare", "docbook"}},
          {{"compare", "report"}, {"", "report"}}}});
}
} // namespace

BlockPtr markdown_draft_file_block() {
    return Block::composite("Read the Markdown body draft",
        {{{"markdown", Type::text}}, {{"draft", Type::block}}},
        {{{"read", markdown_source_block()}, {"convert", formewright::markdown::ast_graph()}},
         {{{"", "markdown"}, {"read", "markdown"}}, {{"read", "source"}, {"convert", "source"}},
          {{"convert", "draft"}, {"", "draft"}}}});
}

BlockPtr markdown_file_block(const fs::path& output, MarkdownReader reader) {
    const Contract contract{text_ports({"markdown"}), text_ports({"ast"})};
    auto read = markdown_source_block();
    auto write = stage("Write the XML AST file", text_ports({"xml"}), "ast", output,
        [](const Paths& in, const fs::path& out) { write_file(out, in.at("xml")); });
    auto logical = Block::composite("Read Markdown into a Pandoc XML AST", contract,
        {{{"read", read}, {"convert", formewright::markdown::ast_graph()}, {"write", write}},
         {{{"", "markdown"}, {"read", "markdown"}}, {{"read", "source"}, {"convert", "source"}},
          {{"convert", "xml"}, {"write", "xml"}}, {{"write", "ast"}, {"", "ast"}}}});
    if (reader == MarkdownReader::peachpup) {
        return logical;
    }
    auto pandoc = stage("Parse Markdown with Pandoc", contract.inputs, "ast", output,
        [](const Paths& in, const fs::path& out) {
            run_process({tools::pandoc, "--from=markdown-raw_html-raw_tex",
                         "--to=xml", "--output=" + utf8(out), in.at("markdown")});
        });
    return logical->with_kernel(pandoc->kernel);
}

BlockPtr publishing_graph(const fs::path& work, MarkdownReader reader) {
    return Block::composite("Formewright publication",
        {text_ports({"markdown", "assets", "layout", "style"}), text_ports({"html", "direct", "docbook", "report"})},
        {{{"prepare", source_graph(work, reader)}, {"html", html_graph(work)}, {"direct", direct_graph(work)},
          {"docbook", docbook_graph(work)}, {"verify", verification_graph(work)}},
         {{{"", "markdown"}, {"prepare", "markdown"}}, {{"", "assets"}, {"prepare", "assets"}},
          {{"", "layout"}, {"prepare", "layout"}}, {{"", "style"}, {"prepare", "style"}},
          {{"prepare", "document"}, {"html", "document"}}, {{"", "style"}, {"html", "style"}},
          {{"prepare", "document"}, {"direct", "document"}}, {{"", "style"}, {"direct", "style"}},
          {{"", "layout"}, {"direct", "layout"}}, {{"prepare", "document"}, {"docbook", "document"}},
          {{"", "style"}, {"docbook", "style"}}, {{"", "layout"}, {"docbook", "layout"}},
          {{"direct", "pdf"}, {"verify", "direct"}}, {{"docbook", "pdf"}, {"verify", "docbook"}},
          {{"html", "html"}, {"", "html"}}, {{"direct", "pdf"}, {"", "direct"}},
          {{"docbook", "pdf"}, {"", "docbook"}}, {{"verify", "report"}, {"", "report"}}}});
}
