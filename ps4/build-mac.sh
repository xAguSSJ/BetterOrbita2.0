#!/usr/bin/env bash
# The same package as build.sh makes, on a Mac: OpenOrbis' macOS tools (they need Rosetta) and Homebrew's llvm@18.
# Usage: SQLITE=<folder with sqlite3.c> [OO_PS4_TOOLCHAIN=~/.local/openorbis] [APP_VERSION=2.50] bash ps4/build-mac.sh
# With DCORD=<folder of dcord-ps4, after its "make inside">: Prospery Launcher + Dcord. Same title, so one replaces the other.
set -euo pipefail
T="${OO_PS4_TOOLCHAIN:-$HOME/.local/openorbis}"; L="${LLVM:-/opt/homebrew/opt/llvm@18/bin}"; LD="${LD_LLD:-$(command -v ld.lld || echo /opt/homebrew/bin/ld.lld)}"
[ -x "$L/ld.lld" ] && LD="$L/ld.lld"
export OO_PS4_TOOLCHAIN="$T"
SQLITE="${SQLITE:?folder with sqlite3.c and sqlite3.h}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; cd "$ROOT"
DCORD="${DCORD:+$(cd "$DCORD" && pwd)}"; OUT=BetterOrbita${DCORD:++Dcord}
B=ps4/build${DCORD:+-dcord}; BIN="$T/bin/macos"; S="$T/samples/hello_world"
TID=IFPS00001; CID=IV0000-${TID}_00-ITEMZFLOWPS50000
APP_VERSION="${APP_VERSION:-2.50}"; VER=$(printf '%02d.%02d' "${APP_VERSION%.*}" "$((10#${APP_VERSION#*.}))")
rm -rf "$B"; mkdir -p "$B"/obj "$B"/pkg/{sce_sys/about,sce_module,assets/fonts,assets/buttons,assets/trophies,assets/sounds,daemon,payload,Media}
# No update check: the original project's next release would otherwise be offered over this one.
printf '#define APP_VERSION "%s"\n#define UPDATE_REPO ""\n' "$APP_VERSION" > "$B/obj/version.h"
sed '/^class Scene2D/,/{/ s/{/{ public:/' "$T/samples/_common/graphics.h" > "$B/obj/graphics.h"
F=(--no-default-config --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -O3 -march=btver2 -DGRAPHICS_USES_FONT -isysroot "$T"
   "-ffile-prefix-map=$ROOT/=" # the builder's folders stay out of the program
   -isystem "$T/include/c++/v1" -isystem "$T/include" -I"$B/obj" -I"$T/samples/_common" -I"$SQLITE" -idirafter "$ROOT/include")
if [ -n "$DCORD" ]; then
  I="$DCORD/build/inside"; [ -f "$I/dcord.o" ] || { echo "first: make -C $DCORD inside"; exit 1; }
  printf '#define DCORD_VERSION "%s"\n' "$(sed -n 's/^VERSION := 0*\([0-9]*\)\.\([0-9]\)\([0-9]\)$/\1.\2.\3/p' "$DCORD/ps4/ui/pkg.mk" | sed 's/\.0$//')" > "$B/obj/dcord_version.h"
  F+=(-DWITH_DCORD -I"$DCORD/ps4/ui")
  # unused code stays out, and the names of its libraries never meet ours: dcord.o shows only what inside.hpp has
  sed 's/KEEP(\(\*(.data.rel.ro[^)]*)\))/\1/' "$T/link.x" > "$B/obj/link.x"
fi
"$L/clang++" "${F[@]}" -Wno-writable-strings -c ps4/main.cpp -o "$B/obj/main.o" & a=$!
"$L/clang++" "${F[@]}" -w -c "$T/samples/_common/graphics.cpp" -o "$B/obj/graphics.o" & b=$!
"$L/clang++" "${F[@]}" -c ps4/daemon.cpp -o "$B/obj/daemon.o" & c=$!
"$L/clang" --no-default-config --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -O2 -w -isysroot "$T" -isystem "$T/include" -DSQLITE_THREADSAFE=0 \
  -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_TEMP_STORE=3 -c "$SQLITE/sqlite3.c" -o "$B/obj/sqlite3.o" & d=$!
for p in $a $b $c $d; do wait "$p"; done
link() { local out="$1"; shift; "$LD" -m elf_x86_64 -pie --script "${SCRIPT:-$T/link.x}" --eh-frame-hdr -L"$T/lib" "$@" "$T/lib/crt1.o" \
  -lc -lkernel -lc++ -lSceVideoOut -lSceSysmodule -lSceFreeType -lScePad -lSceUserService -lSceRtc -lSceSystemService -lSceLncUtil -lSceImeDialog -lSceCommonDialog -o "$out"; }
if [ -n "$DCORD" ]; then
  SCRIPT="$B/obj/link.x" link "$B/obj/app.elf" --gc-sections --wrap=clock_gettime --wrap=realloc "$B/obj/main.o" "$B/obj/graphics.o" "$B/obj/sqlite3.o" "$I/dcord.o" \
    -lSceHttp -lSceSsl -lSceNet -lSceAudioOut -lSceAudioIn
else link "$B/obj/app.elf" --wrap=realloc "$B/obj/main.o" "$B/obj/graphics.o" "$B/obj/sqlite3.o" -lSceHttp -lSceSsl -lSceNet -lSceAudioOut; fi
link "$B/obj/daemon.elf" "$B/obj/daemon.o"
# AutoRun payload: the same plain ELF that ps4/build.sh makes (from Orbita, GPL-3.0)
"$L/clang" --no-default-config --target=x86_64-pc-freebsd12-elf -ffreestanding -fno-builtin -fno-stack-protector -fPIE -O2 -w -isystem "$T/include" -c ps4/autostart.c -o "$B/obj/autostart.o"
"$LD" -m elf_x86_64 -pie -e _start --script "$T/link.x" "$B/obj/autostart.o" -o "$B/pkg/payload/autostart.bin"
# ps4/once.h says why. (dcord.o brings its own.)
if grep -qa "detected recursive initialization" "$B/obj/app.elf"; then echo "OpenOrbis' __cxa_guard_acquire is in it: ps4/once.h is not used"; exit 1; fi
if "$L/llvm-objdump" -d --no-show-raw-insn "$B/obj/app.elf" | grep -E "(call|jmp).*<realloc>" > /dev/null; then echo "OpenOrbis' realloc is in it: ps4/once.h is not used"; exit 1; fi
if grep -qaF "$HOME" "$B/obj/app.elf" "$B/obj/daemon.elf"; then echo "a folder of whoever builds is in it"; exit 1; fi
"$BIN/create-fself-macos" -in="$B/obj/app.elf" -out="$B/obj/app.oelf" --eboot "$B/pkg/eboot.bin" --paid 0x3800000000000011
"$BIN/create-fself-macos" -in="$B/obj/daemon.elf" -out="$B/obj/daemon.oelf" --eboot "$B/pkg/daemon/daemon.self" --paid 0x3800000000000011
cp App-Media-Assets/Media/jb.prx "$B/pkg/Media/"
cp App-Media-Assets/assets/buttons/btn_{l1,r1,X,sq,tri,options}.png "$B/pkg/assets/buttons/"
cp App-Media-Assets/assets/trophies/*.png "$B/pkg/assets/trophies/"; cp App-Media-Assets/assets/sounds/*.pcm "$B/pkg/assets/sounds/"
cp App-Media-Assets/assets/fonts/HelveticaWorld-Multi.ttf "$B/pkg/assets/fonts/default.ttf"
cp "$S/sce_sys/about/right.sprx" "$B/pkg/sce_sys/about/"; cp "$S/sce_module/"*.prx "$B/pkg/sce_module/"
cp ps4/icon0.png ps4/icon0_08.png "$B/pkg/sce_sys/"
if [ -n "$DCORD" ]; then
  mkdir -p "$B/pkg/dcord/meta"; cp -R "$I/assets" "$B/pkg/dcord/"; cp ps4/dcord/* "$B/pkg/dcord/meta/"
  cp "$DCORD/LICENSE" "$B/pkg/dcord/LICENSE.txt"
fi
cd "$B/pkg"
sfo() { "$BIN/PkgTool.Core" sfo_setentry sce_sys/param.sfo "$1" --type "$2" --maxsize "$3" --value "$4"; }
"$BIN/PkgTool.Core" sfo_new sce_sys/param.sfo
sfo APP_TYPE Integer 4 0; sfo ATTRIBUTE Integer 4 18; sfo DOWNLOAD_DATA_SIZE Integer 4 0; sfo SYSTEM_VER Integer 4 0
sfo APP_VER Utf8 8 "$VER"; sfo VERSION Utf8 8 "$VER"; sfo CATEGORY Utf8 4 gde; sfo CONTENT_ID Utf8 48 "$CID"
sfo TITLE_ID Utf8 12 "$TID"; sfo TITLE Utf8 128 "Prospery Launcher${DCORD:+ + Dcord}"; sfo TITLE_08 Utf8 128 "Prospery Launcher${DCORD:+ + Dcord}"
"$BIN/create-gp4" -out ../pkg.gp4 --content-id="$CID" --files "$(find eboot.bin sce_sys sce_module assets daemon payload Media $([ -d dcord ] && echo dcord) -type f | tr '\n' ' ')"
mv ../pkg.gp4 .
sed -i '' 's,<rootdir>,<rootdir><dir targ_name="daemon" /><dir targ_name="payload" /><dir targ_name="Media" />,;s,<dir targ_name="assets">,&<dir targ_name="buttons" /><dir targ_name="trophies" /><dir targ_name="sounds" />,' pkg.gp4
if [ -d dcord ]; then # create-gp4 knows only its own folders
  python3 - <<'PY'
import os, re
def tree(path): return '<dir targ_name="%s">%s</dir>' % (os.path.basename(path), ''.join(tree(os.path.join(path, d)) for d in sorted(os.listdir(path)) if os.path.isdir(os.path.join(path, d))))
s = open('pkg.gp4').read()
assert s.count('<rootdir>') == 1
open('pkg.gp4', 'w').write(s.replace('<rootdir>', '<rootdir>' + tree('dcord')))
PY
fi
"$BIN/PkgTool.Core" pkg_build pkg.gp4 .
"$BIN/PkgTool.Core" pkg_validate "$CID.pkg"
mv "$CID.pkg" "../$OUT-$APP_VERSION.pkg"; ls -l "../$OUT-$APP_VERSION.pkg"
