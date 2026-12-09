// SPDX-License-Identifier: Apache-2.0
#include "process.hpp"

#include <cerrno>
#include <spawn.h>
#include <stdexcept>
#include <system_error>
#include <sys/wait.h>

extern char** environ;

void run_process(const std::vector<std::string>& command) {
    std::vector<char*> arguments;
    for (const auto& argument : command) {
        arguments.push_back(const_cast<char*>(argument.c_str()));
    }
    arguments.push_back(nullptr);

    pid_t pid;
    int error = posix_spawn(&pid, arguments.front(), nullptr, nullptr, arguments.data(), environ);
    if (error) {
        throw std::system_error(error, std::generic_category(), command.front());
    }

    int status;
    while (waitpid(pid, &status, 0) == -1) {
        if (errno != EINTR) {
            throw std::system_error(errno, std::generic_category(), command.front());
        }
    }
    if (!WIFEXITED(status)) {
        throw std::runtime_error(command.front() + " terminated by signal " +
                                 std::to_string(WTERMSIG(status)));
    }
    if (WEXITSTATUS(status) != 0) {
        throw std::runtime_error(command.front() + " exited with status " +
                                 std::to_string(WEXITSTATUS(status)));
    }
}
