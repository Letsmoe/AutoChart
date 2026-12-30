#!/usr/bin/env bash
# Checks formatting and style with pinned tools. With --fix, formats the files instead of complaining.
# usage: lint.sh format [--fix] | scripts | core | game
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."

clangFormat=(uvx --from clang-format==22.1.8 clang-format)
clangTidy=(uvx --from clang-tidy==22.1.8 clang-tidy)
ruff=(uvx ruff==0.17.8)
shellcheck=(uvx --from shellcheck-py==0.12.0.1 shellcheck)
actionlint=(uvx --from actionlint-py==1.7.12.25 actionlint)
prettier=(deno run --no-lock --quiet -A npm:prettier@3.10.3)

sources() {
    find "$@" -name '*.cpp' -print0
}

formattedSources() {
    find core decoration include src tests tools pc/native \( -name '*.cpp' -o -name '*.hpp' -o -name '*.h' \) -print0
}

checkFormat() {
    formattedSources | xargs -0 "${clangFormat[@]}" --dry-run -Werror
    "${ruff[@]}" format --check scripts pc
    "${prettier[@]}" --check .
}

fixFormat() {
    formattedSources | xargs -0 "${clangFormat[@]}" -i
    "${ruff[@]}" format scripts pc
    "${prettier[@]}" --write .
}

checkScripts() {
    "${ruff[@]}" check scripts pc
    "${shellcheck[@]}" --external-sources scripts/*.sh pc/scripts/*.sh
    "${actionlint[@]}"
}

# checkCpp <build directory> <source directories...>
checkCpp() {
    local buildDirectory="$1"
    shift
    if [ ! -f "$buildDirectory/compile_commands.json" ]; then
        echo "Build first: $buildDirectory has no compile_commands.json." >&2
        exit 1
    fi
    sources "$@" | xargs -0 -n 2 -P "$(nproc)" "${clangTidy[@]}" --quiet -p "$buildDirectory"
}

case "${1:-} ${2:-}" in
    "format ") checkFormat ;;
    "format --fix") fixFormat ;;
    "scripts ") checkScripts ;;
    "core ") checkCpp build/host core/src core/localhost decoration/src tests tools ;;
    "game ") checkCpp build/android src ;;
    *)
        echo "usage: $0 format [--fix] | scripts | core | game" >&2
        exit 2
        ;;
esac
