// SPDX-License-Identifier: Apache-2.0
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "process.hpp"

#include <filesystem>
#include <stdexcept>
#include <system_error>

namespace {
std::wstring quote(const std::wstring& value) {
    std::wstring result = L"\"";
    std::size_t slashes = 0;
    for (const wchar_t character : value) {
        if (character == L'\\') {
            ++slashes;
            continue;
        }
        if (character == L'"') {
            result.append(slashes + 1, L'\\');
        }
        result.append(slashes, L'\\');
        result += character;
        slashes = 0;
    }
    result.append(slashes * 2, L'\\');
    return result + L'"';
}
}

void run_process(const std::vector<std::string>& command) {
    std::wstring arguments;
    for (const auto& argument : command) {
        if (!arguments.empty()) {
            arguments += L' ';
        }
        arguments += quote(std::filesystem::path(std::u8string(argument.begin(), argument.end())).wstring());
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    const auto executable = std::filesystem::path(std::u8string(command.front().begin(), command.front().end())).wstring();
    if (!CreateProcessW(executable.c_str(), arguments.data(), nullptr, nullptr, FALSE,
                        0, nullptr, nullptr, &startup, &process)) {
        throw std::system_error(GetLastError(), std::system_category(), command.front());
    }
    CloseHandle(process.hThread);
    DWORD status;
    const bool finished = WaitForSingleObject(process.hProcess, INFINITE) == WAIT_OBJECT_0 &&
                          GetExitCodeProcess(process.hProcess, &status);
    const DWORD error = finished ? 0 : GetLastError();
    CloseHandle(process.hProcess);
    if (!finished) {
        throw std::system_error(error, std::system_category(), command.front());
    }
    if (status != 0) {
        throw std::runtime_error(command.front() + " exited with status " + std::to_string(status));
    }
}
