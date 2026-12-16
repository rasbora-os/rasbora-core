// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "chromiumswitches.h"

#include "base/paths.h"

#include <algorithm>
#include <filesystem>
#include <utility>

namespace fs = std::filesystem;

static bool pathExists(const fs::path &path)
{
    std::error_code error;
    return fs::exists(path, error);
}

static bool hasChromiumResources(const fs::path &directory)
{
    return pathExists(directory / "icudtl.dat") && pathExists(directory / "chrome_100_percent.pak");
}

bool isChromiumProgram(const std::string &program)
{
    const std::string path = program.find('/') != std::string::npos
            ? program
            : cutefish::base::paths::findExecutable(program);
    if (path.empty())
        return false;

    std::error_code error;
    const fs::path binary = fs::canonical(path, error);
    if (error)
        return false;

    // Distribution wrapper scripts in /usr/bin run the real binary from /usr/lib/<name>.
    return hasChromiumResources(binary.parent_path())
        || hasChromiumResources(fs::path("/usr/lib") / binary.filename());
}

// Whether the command already sets the switch, with or without a value.
static bool hasSwitch(const std::vector<std::string> &command, const std::string &name)
{
    return std::any_of(command.begin() + 1, command.end(), [&name](const std::string &argument) {
        return argument == name || argument.starts_with(name + '=');
    });
}

std::vector<std::string> withChromiumSwitches(const std::vector<std::string> &command)
{
    if (command.empty() || !isChromiumProgram(command.front()))
        return command;

    const std::vector<std::pair<std::string, std::string>> switches = {
            // Above scale 1 Chromium positions glyphs at fractions of a pixel and turns hinting
            // off, which leaves text soft at fractional scales; this keeps fontconfig's hinting.
            {"--disable-font-subpixel-positioning", ""},
            // Chromium picks its password store by desktop name and keeps secrets unencrypted
            // on one it does not know, such as Cutefish; Electron then cannot store any.
            {"--password-store", "gnome-libsecret"},
    };

    std::vector<std::string> result = command;
    auto position = result.begin() + 1;
    for (const auto &[name, value] : switches) {
        if (hasSwitch(command, name))
            continue;
        position = result.insert(position, value.empty() ? name : name + '=' + value) + 1;
    }
    return result;
}
