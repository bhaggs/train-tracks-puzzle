#!/bin/sh
# Puts the pinned compiler (Zig's bundled clang) and dsn in .tools/, inside
# this repository. Nothing is installed system-wide.
set -eu
cd "$(dirname "$0")/.."
ZIG_VERSION=0.17.1
DSN_VERSION=0.3.0
git submodule update --init third_party/dessen
mkdir -p .tools/bin

# Downloads fail now and then: try three times.
retry() { "$@" || { sleep 5; "$@"; } || { sleep 20; "$@"; }; }
install_dsn() {
  curl -fsSL "https://raw.githubusercontent.com/Free-Ink/dessen-cli/v$DSN_VERSION/install.sh" -o .tools/install-dsn.sh &&
    DSN_VERSION=$DSN_VERSION DSN_INSTALL_DIR="$PWD/.tools/bin" sh .tools/install-dsn.sh
}

if [ ! -x .tools/zig/ziglang/zig ]; then
  retry python3 -m pip install -q --disable-pip-version-check --only-binary :all: --target .tools/zig "ziglang==$ZIG_VERSION"
fi
if [ ! -x .tools/bin/dsn ]; then
  retry install_dsn
fi
echo "zig $(.tools/zig/ziglang/zig version), $(.tools/bin/dsn --version)"
