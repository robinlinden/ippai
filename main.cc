// SPDX-FileCopyrightText: 2026 Robin Lindén <dev@robinlinden.eu>
//
// SPDX-License-Identifier: BSD-2-Clause

#include <cstddef>
#include <cstdio>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <print>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {

struct ArgInsn {
    std::string name;
    std::optional<std::string> value;
};

auto to_string(ArgInsn const &insn) -> std::string {
    if (!insn.value.has_value()) {
        return std::format("ARG {}", insn.name);
    }

    return std::format("ARG {}={}", insn.name, *insn.value);
}

struct FromInsn {
    std::string image;
    std::optional<std::string> alias;
};

auto to_string(FromInsn const &insn) -> std::string {
    if (!insn.alias.has_value()) {
        return std::format("FROM {}", insn.image);
    }

    return std::format("FROM {} AS {}", insn.image, *insn.alias);
}

using Instruction = std::variant<ArgInsn, FromInsn>;

auto trim(std::string_view s) -> std::string_view {
    auto start = s.find_first_not_of(" \t");
    if (start == std::string_view::npos) {
        return "";
    }

    auto end = s.find_last_not_of(" \t");
    return s.substr(start, end - start + 1);
}

auto split_instruction(std::string_view line)
    -> std::optional<std::pair<std::string_view, std::string_view>> {
    std::size_t pos = line.find_first_of(" \t");
    if (pos == std::string_view::npos || pos == 0) {
        return std::nullopt;
    }

    std::string_view instr = line.substr(0, pos);
    std::string_view rest = trim(line.substr(pos));
    if (rest.empty()) {
        return std::nullopt;
    }

    return std::optional{std::pair(instr, rest)};
}

auto parse_containerfile(std::string_view content) -> std::optional<std::vector<Instruction>> {
    std::vector<Instruction> result;

    for (auto line : content | std::views::split('\n') |
                         std::views::transform([](auto &&rng) -> std::string_view {
                             return {std::ranges::begin(rng), std::ranges::end(rng)};
                         })) {
        line = trim(line);
        if (line.empty() || line.starts_with("#")) {
            continue;
        }

        auto split = split_instruction(line);
        if (!split) {
            return std::nullopt;
        }

        auto [instr, args] = *split;

        if (instr == "FROM") {
            // FROM <image> [AS <alias>]
            if (std::size_t as_pos = args.find(" AS "); as_pos != std::string_view::npos) {
                std::string_view image = trim(args.substr(0, as_pos));
                std::string_view alias = trim(args.substr(as_pos + 4));
                if (image.empty()) {
                    return std::nullopt;
                }

                result.emplace_back(
                    FromInsn{.image = std::string{image}, .alias = std::string{alias}});
            } else {
                if (args.empty()) {
                    return std::nullopt;
                }

                result.emplace_back(FromInsn{.image = std::string{args}});
            }
        } else if (instr == "ARG") {
            // ARG <name>[=<value>]
            if (std::size_t eq_pos = args.find('='); eq_pos != std::string_view::npos) {
                std::string_view name = trim(args.substr(0, eq_pos));
                std::string_view value = trim(args.substr(eq_pos + 1));
                if (name.empty()) {
                    return std::nullopt;
                }

                result.emplace_back(
                    ArgInsn{.name = std::string{name}, .value = std::string{value}});
            } else {
                if (args.empty()) {
                    return std::nullopt;
                }

                result.emplace_back(ArgInsn{.name = std::string{args}});
            }
        } else {
            return std::nullopt;
        }
    }

    return result;
}

} // namespace

auto main(int argc, char **argv) -> int {
    if (argc < 2) {
        char const *program_name = argv[0] != nullptr ? argv[0] : "<bin>";
        std::println(stderr, "Usage: {} <Containerfile path>", program_name);
        return 1;
    }

    char const *containerfile_path = argv[1];
    std::ifstream file{containerfile_path};
    if (!file) {
        std::println(stderr, "Failed to open file: {}", containerfile_path);
        return 1;
    }

    std::string content{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};

    auto instructions = parse_containerfile(content);
    if (!instructions) {
        std::println(stderr, "Failed to parse Containerfile: {}", containerfile_path);
        return 1;
    }

    for (auto const &instruction : *instructions) {
        std::visit([](auto const &insn) { std::println("{}", to_string(insn)); }, instruction);
    }
}
