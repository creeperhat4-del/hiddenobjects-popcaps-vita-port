#!/usr/bin/env bash
# Hidden Objects Collection 1&2 for PS Vita: from your own copies of the PC games to the VPK and the data folders, in one step.
#
#   ./build.sh [options] "/path/to/PopCap Games" [more folders]
#
# Nobody needs all 17 games: the script looks for them in the folders you give and builds the collection from the ones it finds.
#
#   --list          only say which games are there and which are not, and why
#   --only "a b"    only these games (their short names are in games.tsv: mpi aa1 eri ...)
#   --data-only     only the data folders, for the VPK from the Releases page (needs only python3; ffmpeg for the launcher's music)
#
# The result is in release/:
#   HiddenObjectsCollection.vpk    install this on the Vita with VitaShell
#   popcap/                        copy what is in it to ux0:data/popcap/ (your copies of the games: never share them)
#
# Needs Linux with python3 (venv), git, curl, unzip, cmake, ninja and ffmpeg. VitaSDK is installed to ~/vitasdk if $VITASDK points nowhere.
# A step that is done is not repeated: after an error, or when you add a game, just start the script again. JOBS: compile jobs.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; SRC="$HERE/pop86"; TOOLS="$HERE/tools"
W="$HERE/work"; LOG="$W/logs"; OUT="$HERE/release"; JOBS="${JOBS:-$(nproc)}"
OPJ_VER=2.5.4; OPJ_SHA256=a695fbe19c0165f295a8531b1e4e855cd94d0875d2f88ec4b61080677e27188a
TITLE="Hidden Objects Collection 1&2"; TITLEID=PCHO00100; VPK=HiddenObjectsCollection.vpk
say() { printf '\n== %s\n' "$*"; }
die() { printf '\nSTOP: %s\n' "$*" >&2; exit 1; }
again() { local i; for i in 1 2 3; do "$@" && return 0; echo "-- attempt $i failed: $*"; sleep $((i * 10)); done; return 1; }  # for downloads
try() {  # try <name> <what> <command...>: once, with its output in a log file. OK=1: done, OK=0: failed (never call it in an "if" or before "||": bash then goes on after errors inside)
  local name=$1 what=$2 pid; shift 2; OK=1
  [ -e "$LOG/$name.done" ] && { echo "   $what: done before"; return 0; }
  say "$what"
  { set -e; "$@"; } > "$LOG/$name.log" 2>&1 &
  pid=$!
  if wait $pid; then touch "$LOG/$name.done"; else tail -25 "$LOG/$name.log" >&2; echo "-- $what failed. The whole output: $LOG/$name.log" >&2; OK=0; fi
}
step() { try "$@"; [ $OK = 1 ] || die "$2 failed."; }

LIST=0; DATA_ONLY=0; ONLY=""; DIRS=()
while [ $# -gt 0 ]; do
  case "$1" in
    --list) LIST=1;; --data-only) DATA_ONLY=1;; --only) [ $# -gt 1 ] || die "--only needs the short names of games"; ONLY="$2"; shift;;
    -h|--help) sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'; exit 0;; -*) die "unknown option $1 (see --help)";;
    *) [ -d "$1" ] || die "no such folder: $1"; DIRS+=("$(cd "$1" && pwd)");;
  esac; shift
done
[ ${#DIRS[@]} -gt 0 ] || die 'give the folder your games are in: ./build.sh "/path/to/PopCap Games"'

# --- which games are there -------------------------------------------------------------------------------------------------
declare -A PROG NAME ID MEM HEAP DISC INST DATA PACK NPWR TTITLE BACK CROP SUM HOME_ X; KEYS=()
while IFS='|' read -r g prog name id mem heap disc inst data pack npwr ttitle back crop sum; do
  case "$g" in '#'*|'') continue;; esac
  KEYS+=("$g"); PROG[$g]=$prog NAME[$g]=$name ID[$g]=$id MEM[$g]=$mem HEAP[$g]=$heap DISC[$g]=$disc INST[$g]=$inst DATA[$g]=$data PACK[$g]=$pack
  NPWR[$g]=$npwr TTITLE[$g]=$ttitle BACK[$g]=$back CROP[$g]=$crop SUM[$g]=$sum
done < "$HERE/games.tsv"
for g in $ONLY; do [ -n "${PROG[$g]:-}" ] || die "unknown game: $g (known: ${KEYS[*]})"; done
mkdir -p "$LOG" "$OUT/popcap"
command -v python3 > /dev/null || die "please install: python3"
# The disc versions keep each game's own program locked in a .dat file, which names the program's checksum. A program that is not locked is found by its checksum too.
declare -A BYSUM
while IFS= read -r -d '' f; do
  case "${f,,}" in *.dat) s=$(python3 "$TOOLS/program.py" "$f" 2>/dev/null) || continue;; *) s=$(sha256sum "$f"); s=${s%% *};; esac
  [ -n "${BYSUM[$s]:-}" ] || BYSUM[$s]=$f
done < <(find -L "${DIRS[@]}" -maxdepth 4 -type f \( -iname '*.exe' -o -iname '*.dat' \) -size +700k -size -3000k -print0 2>/dev/null)
data_of() { find -L "$1" -maxdepth 2 -type f -iname "$2" -print -quit 2>/dev/null; }
FOUND=(); MISSING=()
for g in "${KEYS[@]}"; do
  [ -z "$ONLY" ] || [[ " $ONLY " == *" $g "* ]] || continue
  p=; for s in ${SUM[$g]//,/ }; do [ -z "$p" ] && [ -n "${BYSUM[$s]:-}" ] && { p=${BYSUM[$s]}; SUM[$g]=$s; }; done
  i=$(find -L "${DIRS[@]}" -maxdepth 4 -type f -iname "${INST[$g]}" -print -quit 2>/dev/null)
  if [ -z "$p" ]; then
    if [ -n "$i" ]; then MISSING+=("${NAME[$g]} ($g): found, but its .dat file is missing or from another version than the one the port was made for")
    else MISSING+=("${NAME[$g]} ($g): not there (Volume ${DISC[$g]})"); fi; continue
  fi
  h=; for d in "$(dirname "$p")" ${i:+"$(dirname "$i")"}; do [ -n "$(data_of "$d" "${DATA[$g]}")" ] && { h=$d; break; }; done
  [ -n "$h" ] || { MISSING+=("${NAME[$g]} ($g): its data file ${DATA[$g]} is not there"); continue; }
  X[$g]=$p; HOME_[$g]=$h; FOUND+=("$g")
done
say "Your games"; for g in "${FOUND[@]}"; do printf '   %-6s %s\n' "$g" "${NAME[$g]}"; done
left_out() { [ ${#MISSING[@]} = 0 ] || { say "Left out"; printf '   %s\n' "${MISSING[@]}"; }; }
[ ${#FOUND[@]} -gt 0 ] || { left_out; die "none of the 17 games found in ${DIRS[*]}"; }
[ $LIST = 0 ] || { left_out; exit 0; }

# --- the data folders: your copies of the games, without the installer's and the copy protection's files --------------------
get_program() {  # the game's own program, unlocked if it has to be, and checked
  local g=$1 o="$W/programs/${PROG[$1]}"; mkdir -p "$W/programs"
  case "${X[$g],,}" in *.dat) python3 "$TOOLS/program.py" "${X[$g]}" "$o";; *) cp -L "${X[$g]}" "$o";; esac
  echo "${SUM[$g]}  $o" | sha256sum -c -
}
make_data() {
  local g=$1 to="$OUT/popcap/$1" z t; rm -rf "$OUT/popcap/${g:?}"; mkdir -p "$to"
  (cd "${HOME_[$g]}" && find -L . -type f ! -iname '*.exe' ! -iname '*.dat' ! -ipath './drm/*' ! -iname 'drm*' ! -iname '*.xml.bin*' ! -iname DynamicContentLib.dll \
    ! -iname LZMA.dll ! -iname log.txt ! -ipath './save/*' -print0) | while IFS= read -r -d '' f; do
    mkdir -p "$to/$(dirname "$f")"; cp -L "${HOME_[$g]}/$f" "$to/$f"; done
  cp "$W/programs/${PROG[$g]}" "$to/${PROG[$g]}"
  case "${PACK[$g]}" in new) t=repack_z.py;; old) t=repack_old.py;; *) return 0;; esac  # pictures and sounds stored without the second packing: quicker to load
  z=$(data_of "$to" "${DATA[$g]}"); rm -f "$W/$g.z" "$W/$g.z.part"; python3 "$TOOLS/$t" "$z" "$W/$g.z"; mv "$W/$g.z" "$z"
}
unpack() { rm -rf "$W/unpacked/${1:?}"; python3 "$TOOLS/unpack.py" "$(data_of "${HOME_[$1]}" "${DATA[$1]}")" "$W/unpacked/$1"; }
make_music() {  # the launcher plays the music of the chosen game's own menu
  local g=$1 q m o="$OUT/popcap/launcher/$1.ogg"; mkdir -p "$OUT/popcap/launcher"; m=$(find "$W/unpacked/$g" -iname mainmenu.ogg | head -1); [ -n "$m" ]
  for q in 4 3 2 1 0; do ffmpeg -v error -y -i "$m" -map 0:a -map_metadata -1 -ar 44100 -ac 2 -c:a libvorbis -q:a $q "$o" < /dev/null; [ "$(stat -c %s "$o")" -gt 1500000 ] || break; done
}
need() { local t m=""; for t in "$@"; do command -v "$t" > /dev/null || m="$m $t"; done; [ -z "$m" ] || die "please install:$m"; }
for g in "${FOUND[@]}"; do
  step "exe_$g" "${NAME[$g]}: its program" get_program "$g"
  step "data_$g" "${NAME[$g]}: its data folder" make_data "$g"
  step "unpack_$g" "${NAME[$g]}: unpacking its pictures and sounds" unpack "$g"
  if command -v ffmpeg > /dev/null; then step "music_$g" "${NAME[$g]}: its menu music for the launcher" make_music "$g"; fi
done
if [ $DATA_ONLY = 1 ]; then left_out; say "Done. Copy what is in release/popcap to ux0:data/popcap/ on the Vita. These are your copies of the games: never share them."; exit 0; fi

# --- tools ------------------------------------------------------------------------------------------------------------------
need git curl unzip cmake ninja ffmpeg
step venv "Python tools (Capstone, Pillow, NumPy, SciPy) in work/venv" \
  bash -c "python3 -m venv '$W/venv' && '$W/venv/bin/pip' install -q 'capstone==5.0.9' 'pillow>=11' numpy scipy"
PY="$W/venv/bin/python"
export VITASDK="${VITASDK:-$HOME/vitasdk}" PATH="${VITASDK:-$HOME/vitasdk}/bin:$PATH"
get_vitasdk() { rm -rf "$W/vdpm"; again git clone -q https://github.com/vitasdk/vdpm "$W/vdpm" && cd "$W/vdpm" && ./bootstrap-vitasdk.sh && ./install-all.sh; }
command -v arm-vita-eabi-gcc > /dev/null || step vitasdk "VitaSDK (downloads about 1 GB)" get_vitasdk
for l in libvita2d.a libSDL2.a libopenmpt.a libvorbisfile.a libmpg123.a libjpeg.a libpng.a liblzma.a libz.a libvitashark.a libSceShaccCgExt.a libpthread.a; do
  [ -f "$VITASDK/arm-vita-eabi/lib/$l" ] || die "$l is missing in VitaSDK: run install-all.sh of https://github.com/vitasdk/vdpm"
done
get_openjpeg() {
  again curl -fsSL -o "$W/openjpeg.tar.gz" "https://github.com/uclouvain/openjpeg/archive/refs/tags/v$OPJ_VER.tar.gz"
  echo "$OPJ_SHA256  $W/openjpeg.tar.gz" | sha256sum -c -
  rm -rf "$W/openjpeg-src" "$W/openjpeg-build" "$W/opj"; mkdir -p "$W/openjpeg-src"; tar -xzf "$W/openjpeg.tar.gz" -C "$W/openjpeg-src" --strip-components 1
  cmake -G Ninja -S "$W/openjpeg-src" -B "$W/openjpeg-build" -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_FLAGS="-O2 -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard" -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON -DBUILD_CODEC=OFF \
    -DBUILD_THIRDPARTY=OFF -DCMAKE_INSTALL_PREFIX="$W/opj"
  ninja -C "$W/openjpeg-build" install
}
step openjpeg "OpenJPEG $OPJ_VER for the Vita" get_openjpeg

# --- each game: its program translated to C and compiled, its trophies --------------------------------------------------------
make_trophies() {
  local g=$1 a="$W/art_$1/trophy"; rm -rf "$W/art_${g:?}"; mkdir -p "$a"; echo "${NPWR[$g]}" > "$a/commid.txt"
  "$PY" -I "$TOOLS/trophy_pack_hog.py" "$g" "$W/unpacked/$g" "$SRC/native/$g/trophies.txt" "$a" "${TTITLE[$g]}" "${BACK[$g]}" "${CROP[$g]}"
}
compile() {
  local g=$1 p=0 log="$LOG/program_$1.log"; rm -rf "$W/out_${g:?}"; mkdir -p "$W/out_$g"
  "$PY" -I "$SRC/pop86.py" "$W/programs/${PROG[$g]}" "$W/out_$g"
  "$PY" -I "$TOOLS/picsizes.py" "$OUT/popcap/$g" "$W/out_$g"  # the sizes of the pictures in your data folder: they load faster on the Vita
  conf() { cmake -G Ninja -S "$SRC" -B "$W/vita_$g" -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" -DOUT="$W/out_$g" -DTITLE="${NAME[$g]}" -DTITLEID="${ID[$g]}" \
    -DGAME_DIR="ux0:data/popcap/$g" -DGAME_EXE="${PROG[$g]}" -DART="$W/art_$g" -DMEM_MB="${MEM[$g]}" -DHEAP_MB="${HEAP[$g]}" -DOPJ="$W/opj" -DPAD_KB="$1"; }
  conf 0
  until nice -n 10 ninja -C "$W/vita_$g" -j "$JOBS" eboot.bin-self; do
    # vita-elf-create refuses code that ends just before a 64 KB boundary: build again with 4 KB more padding
    grep -q "Converting to Sony ELF" "$log" && ! grep -q "error:" "$log" || return 1
    p=$((p + 4)); [ $p -le 12 ] || return 1; echo "-- building again with $p KB padding"; conf $p
  done
  cp "$W/vita_$g/eboot.bin" "$W/$g.bin"; rm -rf "$W/vita_${g:?}" "$W/out_${g:?}"  # (about 300 MB a game)
}
# After an update of the port (git pull) every program is built again; the data folders and the tools are kept
now=$(cd "$HERE" && find pop86 tools/picsizes.py -name __pycache__ -prune -o -path pop86/launcher -prune -o \( -type f -o -type l \) -print | LC_ALL=C sort | xargs cat | sha256sum)
[ "$(cat "$LOG/sources.sum" 2>/dev/null)" = "$now" ] || { rm -f "$LOG"/program_*.done "$LOG"/trophies_*.done; echo "$now" > "$LOG/sources.sum"; }
DONE=()
for g in "${FOUND[@]}"; do
  try "trophies_$g" "${NAME[$g]}: its trophy set, from its own pictures" make_trophies "$g"
  [ $OK = 0 ] || try "program_$g" "${NAME[$g]}: translating and compiling its program (a few minutes)" compile "$g"
  if [ $OK = 1 ]; then DONE+=("$g"); else MISSING+=("${NAME[$g]} ($g): did not build, see $LOG"); fi
done
[ ${#DONE[@]} -gt 0 ] || die "no game was built"

# --- the launcher, from the pictures and sounds of the games that are there ---------------------------------------------------
make_launcher() {
  local a="$W/launcher/launcher" s="$W/stage" g f; export EXTRACTED="$W/launcher/extracted" GAMES="${DONE[*]}" BAKED="$W/launcher/baked" LA="$W/launcher/la" LAYOUT="$W/launcher/src/layout.h" GAMES_TXT="$W/launcher/games.txt"
  rm -rf "$W/launcher" "$s"; mkdir -p "$a"/{art,cut,card,tmp} "$W/launcher/mpine/newart" "$EXTRACTED" "$BAKED" "$LA" "$W/launcher/src" "$s"/{launcher,sce_sys/livearea/contents,sce_sys/trophy}
  cp "$TOOLS"/launcher_art/*.* "$a/"; for g in "${KEYS[@]}"; do echo "$g|${PROG[$g]}|${NAME[$g]}|${ID[$g]}"; done > "$GAMES_TXT"; cd "$a"
  "$PY" - "$W/unpacked" <<'P'
import os,sys
sys.path.insert(0,'.'); import own,shutil
for g in own.OWN: # the folders the picture tools expect, as links to the unpacked games
    s=sys.argv[1]+'/'+g; os.symlink(s,own.EX+own.EXD[g]); os.symlink(s,'art/'+g); os.symlink(s,'../mpine/newart/'+g)
E={'tmp/ees_head.png':'fnt_dialogheader.png'}
for p,g in own.SRC.items():
    if p.startswith('tmp/') and g in own.OWN: shutil.copy('art/%s/%s'%(g,E.get(p,os.path.basename(p))),p)
P
  "$PY" cards.py; "$PY" cut.py; "$PY" bake.py; "$PY" la.py
  "$PY" pack.py "$BAKED" "$s/launcher"; cp "$LA/icon0.png" "$s/sce_sys/"; cp "$LA"/{bg0.png,startup.png,template.xml} "$s/sce_sys/livearea/contents/"; cp "$HERE/licenses/LICENSES.txt" "$s/"
  for g in "${DONE[@]}"; do cp "$W/$g.bin" "$s/$g.self"; mkdir -p "$s/sce_sys/trophy/${NPWR[$g]}_00"; cp "$W/art_$g/trophy/TROPHY.TRP" "$s/sce_sys/trophy/${NPWR[$g]}_00/"; done
  cp "$SRC"/launcher/{main.c,CMakeLists.txt} "$W/launcher/src/"
  cmake -G Ninja -S "$W/launcher/src" -B "$W/launcher/build" -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" -DSTAGE="$s" -DTITLE="$TITLE" -DTITLEID=$TITLEID
  ninja -C "$W/launcher/build" -j "$JOBS"; cp "$W/launcher/build/$TITLEID.vpk" "$OUT/$VPK"
}
rm -f "$LOG/launcher.done"  # always new: it depends on which games there are
step launcher "The launcher and the VPK, with ${#DONE[@]} of 17 games" make_launcher
left_out
say "Done. Install release/$VPK with VitaShell and copy what is in release/popcap to ux0:data/popcap/ on the Vita.
   The folders are your copies of the games: never share them."
