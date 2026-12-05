#if 0 // 2>nul
: <<MKC_BATCH
@echo off
setlocal
set "V=master"
set "CACHE=%USERPROFILE%\.cache\mkc\%V%"
set "URL=https://raw.githubusercontent.com/thaolt/mkc/%V%/mkc.h"
set "INC=-I."
if defined MKC_INCLUDE set "INC=%INC% -I"%MKC_INCLUDE%""
set "INC=%INC% -I"%CACHE%""
if not exist src\public.h if not defined MKC_INCLUDE if not exist mkc.h if not exist "%CACHE%\mkc.h" (
    if "%MKC_OFFLINE%"=="1" (
        echo mkc: required header is not found 1>&2
        exit /b 1
    )
    echo mkc: downloading version %V%...
    if not exist "%CACHE%" mkdir "%CACHE%"
    powershell -NoProfile -ExecutionPolicy Bypass -Command "$ErrorActionPreference='Stop'; [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12; Invoke-WebRequest -UseBasicParsing -Uri '%URL%' -OutFile '%CACHE%\mkc.h.tmp'" || (del /q "%CACHE%\mkc.h.tmp" 2>nul & exit /b 1)
    move /y "%CACHE%\mkc.h.tmp" "%CACHE%\mkc.h" >nul || exit /b 1
)
set "CC_KIND="
where cl >nul 2>&1 && set "CC_KIND=msvc"
if not defined CC_KIND where clang >nul 2>&1 && set "CC_KIND=clang"
if not defined CC_KIND where gcc >nul 2>&1 && set "CC_KIND=gcc"
if not defined CC_KIND (
    echo mkc: no C compiler found ^(tried cl, clang, gcc^) >&2
    exit /b 1
)
set "NEED_BUILD="
if not exist mkc.exe set "NEED_BUILD=1"
if not defined NEED_BUILD xcopy /D /L /Y "mkc.cmd" "mkc.exe" 2>nul | findstr /I /C:"mkc.cmd" >nul && set "NEED_BUILD=1"
if defined NEED_BUILD (
    if "%CC_KIND%"=="msvc" (
        cl /nologo /std:c11 /W3 /D_CRT_SECURE_NO_WARNINGS %INC% /Tcmkc.cmd /Fe:mkc.exe /Fo:mkc.obj || exit /b 1
        del /q mkc.obj 2>nul
    ) else if "%CC_KIND%"=="clang" (
        clang -x c -std=c99 -Wall -Wextra %INC% -o mkc.exe mkc.cmd || exit /b 1
    ) else (
        gcc -x c -std=c99 -Wall -Wextra %INC% -o mkc.exe mkc.cmd || exit /b 1
    )
)
mkc.exe %*
exit /b %ERRORLEVEL%
MKC_BATCH
set -eu
v=master
cache="$HOME/.cache/mkc/$v"
url="https://raw.githubusercontent.com/thaolt/mkc/$v/mkc.h"
compiler="${CC:-}"
[ -n "$compiler" ] || for c in cc gcc clang tcc; do command -v "$c" >/dev/null && { compiler=$c; break; }; done
[ -n "$compiler" ] || { echo "mkc: no C compiler found (tried cc, gcc, clang, tcc)" >&2; exit 1; }
if [ ! -f src/public.h ] && [ -z "${MKC_INCLUDE:-}" ] && [ ! -f ./mkc.h ] && [ ! -f "$cache/mkc.h" ]; then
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
output="./${name%.*}"
if [ -x "$output" ] && [ -z "$(find "$0" -newer "$output")" ]; then
    exec "$output" "$@"
fi
inc="-I. -I$cache"
[ -z "${MKC_INCLUDE:-}" ] || inc="-I$MKC_INCLUDE $inc"
"$compiler" -x c $inc "$0" -o "$output"
if [ -n "$(find "$0" -newer "$output")" ]; then
    echo "mkc: $0 is newer than the built $output; fix the file timestamp or clock" >&2
    exit 1
fi
exec "$output" "$@"
#endif

#define MKC_IMPLEMENTATION
#include <mkc.h>

int main(int argc, char **argv)
{
    mkc_init(argc, argv);

    const char *cc = mkc_var("CC", "cc");
    const char *opt = mkc_var("OPT", "-O2");

    mkc_rule("hello", MKC_DEPS("hello.c"), MKC_CMD(cc, opt, "hello.c", "-o", "$@"));
    mkc_phony("all", MKC_DEPS("hello"), MKC_NOP);
    mkc_phony("run", MKC_DEPS("hello"), MKC_CMD("./hello"));
    mkc_phony("clean", NULL, MKC_RM("hello"));
    mkc_default("all");

    return mkc_run();
}
