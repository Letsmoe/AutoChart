# Where the PC build keeps its tools. Sourced by the other scripts.
# shellcheck shell=bash disable=SC2034
projectRoot="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
toolchainDirectory="${AUTOCHART_PC_TOOLCHAIN:-$projectRoot/.tools/pc}"
mingwDirectory="$toolchainDirectory/llvm-mingw"
referenceDirectory="$toolchainDirectory/references"

export DOTNET_ROOT="$toolchainDirectory/dotnet"
export DOTNET_CLI_HOME="$toolchainDirectory/dotnet-home"
export NUGET_PACKAGES="$toolchainDirectory/nuget"
export DOTNET_CLI_TELEMETRY_OPTOUT=1
export DOTNET_NOLOGO=1
export PATH="$DOTNET_ROOT:$PATH"
