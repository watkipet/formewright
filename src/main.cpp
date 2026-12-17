// SPDX-License-Identifier: Apache-2.0
#include "publishing.hpp"
#include <peachpup/embedded.hpp>
#include <peachpup/viewer.hpp>

#include <algorithm>
#include <cstdlib>

#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <optional>
#include <random>
#include <string_view>

namespace fs = std::filesystem;
using namespace peachpup::runtime;
using peachpup::viewer::GraphViewer;

namespace {
enum class Web { off, open, serve };

Web web_option(std::string_view argument) {
    if (argument == "--web") {
        return Web::open;
    }
    return argument == "--web-no-open" ? Web::serve : Web::off;
}

fs::path path_from_utf8(std::string_view path) {
    return fs::path(std::u8string(path.begin(), path.end()));
}

std::string path_string(const fs::path& path) {
    auto text = fs::absolute(path).generic_u8string();
    return {text.begin(), text.end()};
}

void print_failure(const Failure& failure, const std::string& indent = "") {
    std::cerr << indent << failure.block << ": " << failure.message << '\n';
    for (const auto& cause : failure.causes) {
        print_failure(cause, indent + "  ");
    }
}

MarkdownReader read_reader_option(int argc, char** argv, int& next, MarkdownReader default_reader) {
    if (next >= argc || !std::string_view(argv[next]).starts_with("--reader=")) {
        return default_reader;
    }
    const auto reader = std::string_view(argv[next++]).substr(std::string_view("--reader=").size());
    if (reader == "pandoc") {
        return MarkdownReader::pandoc;
    }
    if (reader == "peachpup") {
        return MarkdownReader::peachpup;
    }
    throw std::invalid_argument("unknown Markdown reader: " + std::string(reader));
}

class Workspace {
public:
    explicit Workspace(const fs::path& output) {
        std::random_device random;
        for (int attempt = 0; attempt < 10; ++attempt) {
            path = output;
            path += ".in-progress-" + std::to_string(random());
            if (fs::create_directory(path)) {
                return;
            }
        }
        throw std::runtime_error("cannot reserve a staging directory");
    }

    ~Workspace() {
        if (!path.empty()) {
            std::error_code error;
            fs::remove_all(path, error);
        }
    }

    void publish(const fs::path& output) {
        if (fs::symlink_status(output).type() != fs::file_type::not_found) {
            throw std::runtime_error("output directory already exists");
        }
        fs::rename(path, output);
        path.clear();
    }

    Workspace(const Workspace&) = delete;
    Workspace& operator=(const Workspace&) = delete;
    fs::path path;
};

GraphDescriptionPtr load_application_description(const EmbeddedRuntime& runtime) {
    const auto directory = executable_path().parent_path();
    const auto* override_graph = std::getenv("FORMEWRIGHT_GRAPH");
    const auto file = override_graph ? path_from_utf8(override_graph)
        : directory / "application.ppgraph";
    return load_graph(file, runtime.load_codec(directory / FORMEWRIGHT_GRAPH_CODEC_FILENAME));
}

const Block& inspect_subtree(const Block& application, std::vector<std::string> path) {
    // Paths starting inside the reflow branch can omit its name.
    if (!path.empty() && application.graph &&
        std::ranges::none_of(application.graph->children,
                             [&](const Child& child) { return child.name == path.front(); })) {
        path.insert(path.begin(), "publication");
    }
    return inspect(application, path);
}

BlockPtr select_peachpup_reader(const BlockPtr& node, std::map<const Block*, BlockPtr>& selected) {
    if (const auto existing = selected.find(node.get()); existing != selected.end()) {
        return existing->second;
    }
    auto result = node;
    if (node->graph && node->native_binding == NativeBinding{"formewright.markdown.pandoc"}) {
        result = node->without_kernel();
    }
    if (result->graph && !result->kernel) {
        std::vector<Child> changed;
        for (const auto& child : result->graph->children) {
            auto replacement = select_peachpup_reader(child.block, selected);
            if (replacement != child.block) {
                changed.push_back({child.name, std::move(replacement)});
            }
        }
        if (!changed.empty()) {
            result = result->with_children(std::move(changed));
        }
    }
    selected.emplace(node.get(), result);
    return result;
}

fs::path block_library() {
    const auto* override_path = std::getenv("FORMEWRIGHT_BLOCK_LIBRARY");
    return override_path ? path_from_utf8(override_path)
        : executable_path().parent_path() / FORMEWRIGHT_BLOCK_LIBRARY_FILENAME;
}

std::unique_ptr<GraphViewer> open_viewer(const Block& root, const NativeModule* module) {
#ifdef FORMEWRIGHT_SOURCE_EDITOR
    if (module) {
        std::map<std::string, NativeModule, std::less<>> modules;
        const auto description = describe_graph(root);
        for (const auto& node : description->definitions) {
            if (node.binding && node.binding->key.starts_with("formewright.")) {
                modules.emplace(node.binding->key, *module);
            }
        }
        return std::make_unique<GraphViewer>(root, std::move(modules), cmake_toolchain());
    }
#endif
    return std::make_unique<GraphViewer>(root);
}

BlockPtr load_application(const EmbeddedRuntime& runtime, const NativeModule& module,
                          const fs::path& work, MarkdownReader reader) {
    const auto description = load_application_description(runtime);
    const auto workspace = work.empty() ? std::string{} : path_string(work);
    auto application = restore_graph(*description, [&](const NativeBinding& binding, const Contract& contract) {
        if (!binding.configuration.empty()) {
            throw std::invalid_argument("unexpected configuration for " + binding.key);
        }
        const auto node = binding.key == "peachpup.execute-collection" && binding.version == 1
            ? Block::execute_collection("Run saved collection")
            : module.create({binding.key, binding.version, workspace});
        if (node->contract != contract || !node->kernel) {
            throw std::invalid_argument("extension contract differs for " + binding.key);
        }
        return node->kernel;
    });
    if (reader == MarkdownReader::peachpup) {
        std::map<const Block*, BlockPtr> selected;
        application = select_peachpup_reader(application, selected);
    }
    return application;
}

int print_markdown_ast(const EmbeddedRuntime& runtime, const fs::path& source, MarkdownReader reader) {
    Workspace work(fs::temp_directory_path() / "formewright-markdown-ast");
    const auto module = runtime.load_native(block_library());
    auto result = runtime.evaluate(load_application(runtime, module, work.path, reader),
                                   {{"content", Value{path_string(source)}}}, {"ast"});
    const auto& ast = result.at("ast");
    if (const auto* failure = std::get_if<Failure>(&ast)) {
        print_failure(*failure);
        return 1;
    }
    const auto& xml_path = std::get<std::string>(std::get<Value>(ast));
    std::ifstream xml(path_from_utf8(xml_path), std::ios::binary);
    if (!xml) {
        throw std::runtime_error("cannot open the generated AST");
    }
    const std::string contents{std::istreambuf_iterator<char>(xml), {}};
    if (xml.bad()) {
        throw std::runtime_error("cannot read the generated AST");
    }
    std::cout << contents;
    return std::cout ? 0 : 1;
}

void print_draft(BlockPtr block, const std::string& indent = "") {
    std::cout << block->name << '\n';
    for (const auto& [name, signal] : read_values(std::move(block))) {
        const auto& value = std::get<Value>(signal);
        std::cout << indent << "  " << name << " = ";
        if (const auto* child = std::get_if<BlockPtr>(&value)) {
            print_draft(*child, indent + "  ");
        } else if (const auto* text = std::get_if<std::string>(&value)) {
            std::cout << std::quoted(*text) << '\n';
        } else {
            std::cout << std::get<std::int64_t>(value) << '\n';
        }
    }
}

int print_markdown_draft(const EmbeddedRuntime& runtime, const fs::path& source) {
    const auto module = runtime.load_native(block_library());
    const auto result = runtime.evaluate(load_application(runtime, module, {}, MarkdownReader::peachpup),
                                         {{"content", Value{path_string(source)}}}, {"draft"});
    const auto& draft = result.at("draft");
    if (const auto* failure = std::get_if<Failure>(&draft)) {
        print_failure(*failure);
        return 1;
    }
    print_draft(std::get<BlockPtr>(std::get<Value>(draft)));
    return std::cout ? 0 : 1;
}
} // namespace

int main(int argc, char** argv) try {
    EmbeddedRuntime runtime;
    const std::string_view command = argc >= 2 ? argv[1] : "";
    if (command == "markdown-draft" && argc == 3) {
        return print_markdown_draft(runtime, path_from_utf8(argv[2]));
    }
    if (const auto web = web_option(command); web != Web::off) {
        const auto application = inspect_graph(*load_application_description(runtime));
        std::optional<NativeModule> module;
#ifdef FORMEWRIGHT_SOURCE_EDITOR
        try {
            module = runtime.load_native(block_library());
        } catch (const std::exception& error) {
            std::cerr << "Source editing unavailable: " << error.what() << '\n';
        }
#endif
        auto viewer = open_viewer(inspect_subtree(*application, {argv + 2, argv + argc}),
                                  module ? &*module : nullptr);
        peachpup::viewer::announce(*viewer, web == Web::open, std::cerr);
        viewer->wait();
        return 0;
    }
    int next = 2;
    auto web = Web::off;
    std::string fonts;
    auto reader = command == "markdown-ast" ? MarkdownReader::peachpup : MarkdownReader::pandoc;
    if (command == "publish") {
        while (next < argc) {
            const std::string_view option = argv[next];
            if (const auto mode = web_option(option); mode != Web::off) {
                web = mode;
                ++next;
            } else if (option.starts_with("--fonts=")) {
                const auto value = option.substr(8);
                if (value.empty()) {
                    throw std::invalid_argument("provide a file path with --fonts");
                }
                fonts = path_string(path_from_utf8(value));
                ++next;
            } else if (option.starts_with("--reader=")) {
                reader = read_reader_option(argc, argv, next, reader);
            } else {
                break;
            }
        }
    } else {
        reader = read_reader_option(argc, argv, next, reader);
    }
    if (command == "--inspect" || command == "--mermaid") {
        const auto graph = inspect_graph(*load_application_description(runtime));
        const auto& block = inspect_subtree(*graph, {argv + next, argv + argc});
        std::cout << (command == "--mermaid" ? mermaid(block) : describe(block));
        return 0;
    }
    if (command == "markdown-ast" && argc - next == 1) {
        return print_markdown_ast(runtime, path_from_utf8(argv[next]), reader);
    }
    if (command != "publish" || argc - next != 5) {
        std::cerr << "Usage: formewright publish [--reader=pandoc|peachpup] [--web|--web-no-open] "
                     "[--fonts=FOP.xml] CONTENT LAYOUT.xml STYLE.xml ASSETS OUTPUT\n"
                     "       formewright markdown-ast [--reader=peachpup|pandoc] CONTENT.md\n"
                     "       formewright markdown-draft CONTENT.md\n"
                     "       formewright --inspect|--mermaid [--reader=pandoc|peachpup] [CHILD ...]\n"
                     "       formewright --web|--web-no-open [CHILD ...]\n";
        return 2;
    }
    auto output = fs::absolute(path_from_utf8(argv[next + 4])).lexically_normal();
    if (output.filename().empty() && output.has_relative_path()) {
        output = output.parent_path();
    }
    if (fs::symlink_status(output).type() != fs::file_type::not_found) {
        throw std::runtime_error("output directory already exists");
    }

    Workspace work(output);
    const auto module = runtime.load_native(block_library());
    auto application = load_application(runtime, module, work.path, reader);
    const auto layout = path_string(path_from_utf8(argv[next + 1]));
    const auto classification = runtime.evaluate(application, {{"layout", Value{layout}}}, {"layout-mode"});
    const auto& mode = classification.at("layout-mode");
    if (const auto* failure = std::get_if<Failure>(&mode)) {
        print_failure(*failure);
        return 1;
    }
    const auto& layout_mode = std::get<std::string>(std::get<Value>(mode));
    const bool fixed = layout_mode == "fixed";
    if (!fixed && layout_mode != "flow") {
        throw std::runtime_error("unexpected layout mode: " + layout_mode);
    }
    std::unique_ptr<GraphViewer> viewer;
    if (web != Web::off) {
        viewer = open_viewer(inspect(*application, {fixed ? "fixed" : "publication"}), &module);
        peachpup::viewer::announce(*viewer, web == Web::open, std::cerr);
    }
    Signals inputs{{"content", Value{path_string(path_from_utf8(argv[next]))}},
         {"layout", Value{layout}},
         {"style", Value{path_string(path_from_utf8(argv[next + 2]))}},
         {"assets", Value{path_string(path_from_utf8(argv[next + 3]))}},
         {"fonts", Value{std::move(fonts)}}};
    auto outputs = runtime.evaluate(std::move(application), inputs,
        fixed ? std::vector<std::string>{"fixed-html", "fixed-direct"}
              : std::vector<std::string>{"html", "direct", "docbook", "report"});
    bool failed = false;
    for (const auto& [port, signal] : outputs) {
        if (const auto* failure = std::get_if<Failure>(&signal)) {
            std::cerr << port << '\n';
            print_failure(*failure, "  ");
            failed = true;
        }
    }
    if (failed) {
        return 1;
    }
    work.publish(output);
    std::cout << path_string(output) << '\n';
    if (viewer) {
        std::cout.flush();
        viewer->wait();
    }
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
