#if 0
set -eu
v=master
cache="$HOME/.cache/mkc/$v"
url="https://raw.githubusercontent.com/thaolt/mkc/$v/mkc.h"
compiler="${CC:-}"
[ -n "$compiler" ] || for c in cc gcc clang tcc; do command -v "$c" >/dev/null && { compiler=$c; break; }; done
[ -n "$compiler" ] || { echo "mkc: no C compiler found (tried cc, gcc, clang, tcc)" >&2; exit 1; }
if [ ! -f ./mkc.h ] && [ ! -f "$cache/mkc.h" ]; then
    [ "${MKC_OFFLINE:-0}" != 1 ] || { echo "mkc: required header is not found" >&2; exit 1; }
    echo "mkc: downloading version $v..." >&2
    (
        umask 077
        mkdir -p "$cache"
        tmp=$(mktemp "$cache/mkc.h.XXXXXX")
        trap 'rm -f "$tmp"' 0
        curl --proto '=https' --proto-redir '=https' -fsSL "$url" -o "$tmp"
        mv "$tmp" "$cache/mkc.h"
    )
fi
name="${0##*/}"
output="./${name%.*}${name##*.}"
"$compiler" -I. -I"$cache" "$0" -o "$output"
exec "$output" "$@"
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
