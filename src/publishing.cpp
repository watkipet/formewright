// SPDX-License-Identifier: Apache-2.0
#include "publishing.hpp"
#include "markdown_graph.hpp"
#include "markdown_syntax.hpp"
#include "agent_batch.hpp"
#include "process.hpp"
#include "tools.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <mutex>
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

class MarkdownFile {
public:
    explicit MarkdownFile(const std::string& path) : path_(path), file_(open(path_from_utf8(path)), std::fclose) {
        if (!file_) {
            throw std::runtime_error("cannot open " + path);
        }
    }

    std::string read_line(std::int64_t offset) {
        std::lock_guard lock(mutex_);
        if (offset < 0) {
            throw std::invalid_argument("invalid Markdown stream position");
        }
        auto* file = file_.get();
        if (offset != offset_) {
            std::clearerr(file);
#ifdef _WIN32
            const auto status = _fseeki64(file, offset, SEEK_SET);
#else
            const auto status = ::fseeko(file, offset, SEEK_SET);
#endif
            if (status != 0) {
                throw std::runtime_error("cannot seek in " + path_);
            }
        }
        std::string line;
        for (int byte; (byte = std::fgetc(file)) != EOF;) {
            line += static_cast<char>(byte);
            if (byte == '\r') {
                const auto next = std::fgetc(file);
                if (next == '\n') {
                    line += '\n';
                } else if (next != EOF && std::ungetc(next, file) == EOF) {
                    throw std::runtime_error("cannot read ahead in " + path_);
                }
            }
            if (byte == '\r' || byte == '\n') {
                break;
            }
        }
        if (std::ferror(file)) {
            throw std::runtime_error("cannot read " + path_);
        }
        offset_ = offset + static_cast<std::int64_t>(line.size());
        return line;
    }

private:
    static std::FILE* open(const fs::path& path) {
#ifdef _WIN32
        return _wfopen(path.c_str(), L"rb");
#else
        return std::fopen(path.c_str(), "rb");
#endif
    }

    std::string path_;
    std::unique_ptr<std::FILE, decltype(&std::fclose)> file_;
    std::mutex mutex_;
    std::int64_t offset_ = 0;
};

BlockPtr line_cursor(std::int64_t offset, std::int64_t index) {
    return Block::values("Markdown position", {{"offset", Value{offset}}, {"index", Value{index}}});
}

BlockPtr line_producer(const std::string& path, BlockPtr factory) {
    auto file = std::make_shared<MarkdownFile>(path);
    return Block::primitive("Read one Markdown line on demand",
        {{{"state", Type::block}}, {{"step", Type::block, "peachpup.enumeration-step"}}},
        [file = std::move(file), factory = std::move(factory)](const Signals& in, const ExecutionContext& execution) {
            using namespace formewright::markdown;
            const auto& state = draft_fields(field<BlockPtr>(in, "state"));
            const auto offset = field<std::int64_t>(state, "offset");
            const auto index = field<std::int64_t>(state, "index");
            auto bytes = file->read_line(offset);
            if (bytes.empty()) {
                return Signals{{"step", Value{Block::enumeration_end()}}};
            }
            try {
                const auto length = static_cast<std::int64_t>(bytes.size());
                auto line = formewright::instantiate(factory, {{"bytes", Value{std::move(bytes)}},
                                                                {"first", Value{index == 0}}}, execution);
                return Signals{{"step", Value{Block::yield_item(std::move(line), line_cursor(offset + length, index + 1))}}};
            } catch (const std::exception& error) {
                throw std::runtime_error("line-" + std::to_string(index + 1) + ": " + error.what());
            }
        });
}

void saxon(const std::string& input, const char* stylesheet, const fs::path& output,
           const std::vector<std::string>& parameters = {}) {
    std::vector<std::string> args{tools::java, "-jar", tools::saxon,
        "-dtd:off", "-expand:off", "-s:" + input,
        "-xsl:" + utf8(path_from_utf8(tools::transforms) / stylesheet), "-o:" + utf8(output)};
    args.insert(args.end(), parameters.begin(), parameters.end());
    run_process(args);
}

BlockPtr pdf_renderer(const fs::path& work, const char* filename, bool fixed = false) {
    return stage("Render XSL-FO with Apache FOP", fixed ? text_ports({"fo", "fonts"}) : text_ports({"fo"}), "pdf",
        work / filename, [](const Paths& in, const fs::path& out) {
            const fs::path home = path_from_utf8(tools::fop);
#ifdef _WIN32
            constexpr char separator = ';';
#else
            constexpr char separator = ':';
#endif
            const auto classpath = utf8(home / "build" / "*") + separator + utf8(home / "lib" / "*");
            std::vector<std::string> args{tools::java, "-Djava.awt.headless=true", "-Duser.timezone=UTC",
                         "-Duser.language=en", "-Duser.country=US", "-cp", classpath,
                         tools::fop_renderer, in.at("fo"), utf8(out), tools::unicode_font};
            if (const auto fonts = in.find("fonts"); fonts != in.end() && !fonts->second.empty()) {
                args.push_back(fonts->second);
            }
            run_process(args);
        });
}

BlockPtr pdf_text(const fs::path& work, const char* filename) {
    return stage("Extract PDF text", text_ports({"pdf"}), "text", work / filename,
            [](const Paths& in, const fs::path& out) {
                run_process({tools::pdf_text, "-nopgbrk", in.at("pdf"), utf8(out)});
            });
}

BlockPtr asset_node(std::string_view key, const fs::path& work) {
    const auto out = work / "assets";
    if (key == "assets.discover") {
        return Block::primitive("Discover checked-in SVG assets",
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
    }
    if (key == "assets.copy") {
        return Block::primitive("Copy SVG file",
            {{{"source", Type::text}}, {{"asset", Type::text}}}, [out](const Signals& in) {
                const auto source = path_from_utf8(std::get<std::string>(std::get<Value>(in.at("source"))));
                const auto target = out / source.filename();
                fs::copy_file(source, target);
                return Signals{{"asset", Value{utf8(target)}}};
            });
    }
    if (key == "assets.finish") {
        return Block::primitive("Verify asset copies and export their graph",
            {{{"results", Type::block}, {"graph", Type::block}}, {{"assets", Type::text}}},
            [out](const Signals& in) {
                const auto& results = std::get<BlockPtr>(std::get<Value>(in.at("results")));
                if (!formewright::collected_text(results).empty()) {
                    const auto& graph = *std::get<BlockPtr>(std::get<Value>(in.at("graph")));
                    write_file(out.parent_path() / "asset-copy.mmd", mermaid(graph));
                }
                return Signals{{"assets", Value{utf8(out)}}};
            });
    }
    return {};
}

} // namespace

BlockPtr publishing_node(std::string_view key, const fs::path& work) {
    if (key == "layout.mode") {
        return Block::primitive("Read publication layout mode", {text_ports({"layout"}), text_ports({"mode"})},
            [out = work / "layout-mode.txt"](const Signals& in) {
                const auto& layout = std::get<std::string>(std::get<Value>(in.at("layout")));
                saxon(layout, "layout-mode.xsl", out);
                std::ifstream file(out, std::ios::binary);
                std::string mode;
                if (!std::getline(file, mode)) {
                    throw std::runtime_error("cannot read mode from " + layout);
                }
                file.close();
                fs::remove(out);
                return Signals{{"mode", Value{std::move(mode)}}};
            });
    }
    if (key == "fixed.assets") {
        return stage("Stage local artwork", text_ports({"assets"}), "assets", work / "assets",
            [](const Paths& in, const fs::path& out) {
                fs::create_directory(out);
                for (const auto& entry : fs::directory_iterator(path_from_utf8(in.at("assets")))) {
                    const auto extension = entry.path().extension();
                    if (entry.symlink_status().type() == fs::file_type::regular &&
                        (extension == ".png" || extension == ".jpg" || extension == ".jpeg")) {
                        fs::copy_file(entry.path(), out / entry.path().filename());
                    }
                }
            });
    }
    if (key == "fixed.assemble") {
        return stage("Validate and assemble fixed pages", text_ports({"layout", "style", "content", "assets"}),
            "document", work / "publication.xml", [](const Paths& in, const fs::path& out) {
                saxon(in.at("layout"), "fixed-assemble.xsl", out,
                      {"content-uri=" + file_uri(path_from_utf8(in.at("content"))),
                       "style-uri=" + file_uri(path_from_utf8(in.at("style"))),
                       "asset-uri=" + file_uri(path_from_utf8(in.at("assets"))) + "/"});
            });
    }
    if (key == "fixed.html") {
        return stage("Render fixed pages as HTML", text_ports({"document"}), "html", work / "index.html",
            [](const Paths& in, const fs::path& out) { saxon(in.at("document"), "fixed-html.xsl", out); });
    }
    if (key == "fixed.fo") {
        return stage("Render fixed pages as XSL-FO", text_ports({"document"}), "fo", work / "direct.fo",
            [](const Paths& in, const fs::path& out) { saxon(in.at("document"), "fixed-fo.xsl", out); });
    }
    if (key == "fixed.pdf") {
        return pdf_renderer(work, "direct.pdf", true);
    }
    if (key.starts_with("assets.")) {
        return asset_node(key, work);
    }
    if (key == "markdown.read.open") {
        return Block::primitive("Open Markdown line producer",
            {{{"markdown", Type::text}, {"factory", Type::block}}, {{"producer", Type::block}, {"state", Type::block}}},
            [](const Signals& in) {
                const auto& path = std::get<std::string>(std::get<Value>(in.at("markdown")));
                const auto& factory = std::get<BlockPtr>(std::get<Value>(in.at("factory")));
                return Signals{{"producer", Value{line_producer(path, factory)}},
                               {"state", Value{line_cursor(0, 0)}}};
            });
    }
    if (key == "markdown.write") {
        return stage("Write the XML AST file", text_ports({"xml"}), "ast", work / "pandoc.xml",
            [](const Paths& in, const fs::path& out) { write_file(out, in.at("xml")); });
    }
    if (key == "markdown.pandoc") {
        return stage("Parse Markdown with Pandoc", text_ports({"markdown"}), "ast", work / "pandoc.xml",
            [](const Paths& in, const fs::path& out) {
                run_process({tools::pandoc, "--from=markdown-raw_html-raw_tex",
                             "--to=xml", "--output=" + utf8(out), in.at("markdown")});
            });
    }
    if (key == "diagrams.extract") {
        return stage("Extract Mermaid source from the AST", text_ports({"ast"}),
            "sources", work / "mermaid", [](const Paths& in, const fs::path& out) {
                fs::create_directory(out);
                saxon(in.at("ast"), "mermaid-sources.xsl", out / "sources.xml");
            });
    }
    if (key == "diagrams.render") {
        return stage("Render missing Mermaid diagrams", text_ports({"assets", "sources"}),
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
    }
    if (key == "diagrams.print") {
        return stage("Prepare generated SVG for both PDF renderers",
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
    }
    if (key == "publication.normalize") {
        return stage("Resolve IDs, references, geometry and assets",
            text_ports({"ast", "assets", "layout", "style"}), "document",
            work / "publication.xml", [](const Paths& in, const fs::path& out) {
                saxon(in.at("ast"), "normalize.xsl", out,
                      {"asset-uri=" + file_uri(path_from_utf8(in.at("assets"))) + "/",
                       "layout-uri=" + file_uri(path_from_utf8(in.at("layout"))),
                       "style-uri=" + file_uri(path_from_utf8(in.at("style")))});
            });
    }
    if (key == "html.css") {
        return stage("Generate CSS", text_ports({"style"}), "css", work / "style.css",
            [](const Paths& in, const fs::path& out) { saxon(in.at("style"), "css.xsl", out); });
    }
    if (key == "html.render") {
        return stage("Render HTML", text_ports({"document", "css"}), "html",
            work / "index.html", [](const Paths& in, const fs::path& out) {
                run_process({tools::pandoc, "--from=xml", "--to=html5", "--standalone",
                    "--css=" + utf8(path_from_utf8(in.at("css")).filename()), "--output=" + utf8(out),
                    in.at("document")});
            });
    }
    if (key == "direct.fo") {
        return stage("Map publication AST directly to XSL-FO",
            text_ports({"document", "style", "layout"}), "fo", work / "direct.fo",
            [](const Paths& in, const fs::path& out) {
                saxon(in.at("document"), "direct-fo.xsl", out,
                      {"style-uri=" + file_uri(path_from_utf8(in.at("style"))),
                       "layout-uri=" + file_uri(path_from_utf8(in.at("layout")))});
            });
    }
    if (key == "direct.pdf") {
        return pdf_renderer(work, "direct.pdf");
    }
    if (key == "docbook.generate") {
        return stage("Generate DocBook 5", text_ports({"document"}), "docbook",
            work / "docbook-pandoc.xml", [](const Paths& in, const fs::path& out) {
                run_process({tools::pandoc, "--from=xml", "--to=docbook5", "--standalone",
                             "--top-level-division=section", "--output=" + utf8(out), in.at("document")});
            });
    }
    if (key == "docbook.validate") {
        return stage("Restore figure IDs and validate DocBook links",
            text_ports({"docbook", "document"}), "docbook", work / "docbook.xml",
            [](const Paths& in, const fs::path& out) {
                saxon(in.at("docbook"), "docbook-identifiers.xsl", out,
                      {"publication-uri=" + file_uri(path_from_utf8(in.at("document")))});
            });
    }
    if (key == "docbook.fo") {
        return stage("Apply DocBook XSL stylesheets", text_ports({"docbook", "style", "layout"}),
            "fo", work / "docbook.fo", [](const Paths& in, const fs::path& out) {
                saxon(in.at("docbook"), "docbook-parameters.xsl", out.parent_path() / "docbook-params.xsl",
                      {"style-uri=" + file_uri(path_from_utf8(in.at("style"))),
                       "layout-uri=" + file_uri(path_from_utf8(in.at("layout"))),
                       "docbook-uri=" + file_uri(path_from_utf8(tools::docbook_fo))});
                run_process({tools::xsltproc, "--nonet", "--output", utf8(out),
                    utf8(out.parent_path() / "docbook-params.xsl"), in.at("docbook")});
            });
    }
    if (key == "docbook.pdf") {
        return pdf_renderer(work, "docbook.pdf");
    }
    if (key == "verify.direct-text") {
        return pdf_text(work, "direct.txt");
    }
    if (key == "verify.docbook-text") {
        return pdf_text(work, "docbook.txt");
    }
    if (key == "verify.normalize") {
        return Block::primitive("Normalize extraction whitespace",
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
    }
    if (key == "verify.compare") {
        return stage("Compare normalized text", text_ports({"direct", "docbook"}), "report",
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
    }
    return {};
}
