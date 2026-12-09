// SPDX-License-Identifier: Apache-2.0
#include "publishing.hpp"

#include <iostream>
#include <random>
#include <string_view>

namespace fs = std::filesystem;
using namespace peachpup::runtime;

namespace {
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
} // namespace

int main(int argc, char** argv) try {
    if (argc >= 2) {
        const std::string_view command = argv[1];
        if (command == "--inspect" || command == "--mermaid") {
            const std::vector<std::string> path(argv + 2, argv + argc);
            const auto graph = publishing_graph({});
            const auto& block = inspect(*graph, path);
            std::cout << (command == "--inspect" ? describe(block) : mermaid(block));
            return 0;
        }
    }
    if (argc != 7 || std::string_view(argv[1]) != "publish") {
        std::cerr << "Usage: formewright publish CONTENT.md LAYOUT.xml STYLE.xml ASSETS OUTPUT\n"
                     "       formewright --inspect [CHILD ...] | --mermaid [CHILD ...]\n";
        return 2;
    }
    auto output = fs::absolute(path_from_utf8(argv[6])).lexically_normal();
    if (output.filename().empty() && output.has_relative_path()) {
        output = output.parent_path();
    }
    if (fs::symlink_status(output).type() != fs::file_type::not_found) {
        throw std::runtime_error("output directory already exists");
    }

    Workspace work(output);
    Runner runner(publishing_graph(work.path));
    auto outputs = runner.read({{"markdown", Value{path_string(path_from_utf8(argv[2]))}},
                                {"layout", Value{path_string(path_from_utf8(argv[3]))}},
                                {"style", Value{path_string(path_from_utf8(argv[4]))}},
                                {"assets", Value{path_string(path_from_utf8(argv[5]))}}});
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
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
