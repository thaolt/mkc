#!/bin/sh
#if 0
set -eu

version="master"
cache="$HOME/.cache/mkc/$version"
url="https://raw.githubusercontent.com/thaolt/mkc/$version/mkc.h"

compiler="${MKC_CC:-cc}"

if [ -z "${MKC_CC:-}" ] && command -v tcc >/dev/null 2>&1; then
    compiler=tcc
fi

if [ ! -f "$(dirname "$0")/mkc.h" ] && [ ! -f "$cache/mkc.h" ]; then
    if [ "${MKC_OFFLINE:-0}" = "1" ]; then
        echo "mkc: required header is not cached" >&2
        exit 1
    fi

    echo "mkc: downloading version $version..." >&2

    (
        umask 077
        mkdir -p "$cache"
        tmp=$(mktemp "$cache/mkc.h.XXXXXX")
        trap 'rm -f "$tmp"' 0

        curl --proto '=https' --proto-redir '=https' \
             -fsSL "$url" -o "$tmp"

        mv "$tmp" "$cache/mkc.h"
    )
fi

name="${0##*/}"
output="./${name%.*}${name##*.}"

tmp=$(mktemp -d ./.mkc-bootstrap.XXXXXX)
trap 'rm -rf "$tmp"' 0

sed '1s/.*//' "$0" > "$tmp/main.c"

"$compiler" \
    -I"$(dirname "$0")" \
    -I"$cache" \
    "$tmp/main.c" \
    -o "$tmp/mkc"

mv -f "$tmp/mkc" "$output"
rm -rf "$tmp"
trap - 0
MKC_BOOTSTRAPPED=1 exec "$output" "$@"
#endif

#define MKC_IMPLEMENTATION
#include <mkc.h>

int main(int argc, char **argv)
{
    mkc_init(argc, argv);

    const char *cc = mkc_var("CC", "cc");
    const char *opt = mkc_var("OPT", "-O2");

    mkc_file("hello",
        MKC_DEPS("hello.c"),
        MKC_CMD(cc, opt, "hello.c", "-o", "hello")
    );

    mkc_alias("all", MKC_DEPS("hello"));
    mkc_task("run", MKC_DEPS("hello"), MKC_CMD("./hello"));
    mkc_task("clean", NULL, MKC_RM("hello"));
    mkc_default("all");

    return mkc_run();
}
