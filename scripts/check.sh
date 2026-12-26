#!/usr/bin/env bash
# Jelly5-IPTV — everything that can be checked without the console, in one go:
#   1. the host tests that need no server (with ASan and UBSan where the host's compiler has them)
#   2. the PS5 build
#   3. the built app: warnings the build did not have before, the kernel imports, the package's
#      integrity, the title's parameters, and that the app holds this revision's code
# It ends with one line per check and exits 0 only when none failed. What only the console can
# show (IPTV-PATCHES.md, "The console test") is listed last. A test that fails, or that this host
# cannot run, never keeps the build from being made: it is said at the end, beside the build.
# SPDX-License-Identifier: GPL-3.0-or-later
#
#   bash scripts/check.sh               # on the shared host: builds with scripts/build-on-shared-host.sh
#   BUILD=plain bash scripts/check.sh   # where the toolchain is set up already: app/scripts/build.sh --release
#   BUILD=0 bash scripts/check.sh       # no build: checks the last one
#   DIAG=0, JOBS=n                      # as scripts/build-on-shared-host.sh takes them
# Everything it prints is also in toolchain/logs/check.log, and each test's own output in
# toolchain/logs/check-<test>.log. Nothing here talks to a Jellyfin server or to the console.
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_MODE="${BUILD:-shared}"
DIAG="${DIAG:-1}"
LLVM_DIR="${LLVM_DIR:-$HOME/llvm18}"
LOGS="$ROOT/toolchain/logs"
BASE_0_9_0="ff78946"   # Release Jelly5 0.9.0: what the fork's patches are on
mkdir -p "$LOGS"
cd "$ROOT" || exit 1
exec > >(tee "$LOGS/check.log") 2>&1   # one file to send when something is wrong
TEE=$!
TMP=""
trap '[[ -n "$TMP" ]] && rm -rf -- "$TMP"; exec >&- 2>&-; wait "$TEE" 2>/dev/null' EXIT   # (the last lines are out before the prompt)

NICE=(nice -n 19)
command -v ionice >/dev/null 2>&1 && NICE+=(ionice -c 2 -n 7)

RESULTS=()
FAILED=0
pass() { RESULTS+=("  ok    $1"); printf '  ok    %s\n' "$1"; }
fail() { RESULTS+=("  FAIL  $1"); printf '  FAIL  %s\n' "$1"; FAILED=$((FAILED + 1)); }
note() { RESULTS+=("  note  $1"); printf '  note  %s\n' "$1"; }
log()  { printf '\n==> %s\n' "$*"; }

# ---- 0. the revision ------------------------------------------------------------------------
rev="$(git rev-parse --short HEAD 2>/dev/null || echo unknown)"
branch="$(git rev-parse --abbrev-ref HEAD 2>/dev/null || echo unknown)"
log "Jelly5-IPTV $rev on $branch, in ${ROOT/#$HOME/\~}"
if [[ -n "$(git status --porcelain --untracked-files=no 2>/dev/null)" ]]; then
    note "the folder has changes that are not committed: the build is not exactly $rev"
fi
up="$(git rev-parse --short '@{upstream}' 2>/dev/null || true)"
if [[ -n "$up" && "$up" != "$rev" ]]; then
    note "this folder is at $rev and its remote branch, as last fetched, at $up: 'git pull' first if you meant the newest"
fi

# ---- 1. host tests --------------------------------------------------------------------------
log "1/3 host tests (no server, no console)"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/jelly5-check.XXXXXX")"
printf 'int main(void) { return 0; }\n' > "$TMP/t.c"
printf '#include <string>\nint main() { std::string s("x"); return (int)s.size() - 1; }\n' > "$TMP/t.cpp"
runs() {   # $1: compiler, $2: source, the rest: flags -> 0 when it compiles, links and runs
    local cc="$1" src="$2"; shift 2
    command -v "$cc" >/dev/null 2>&1 || return 1
    "$cc" "$@" "$src" -o "$TMP/t.out" >/dev/null 2>&1 && "$TMP/t.out" >/dev/null 2>&1
}
SAN=(-fsanitize=address,undefined)
pick() {   # $1: source, $2...: candidates -> the first that builds with the sanitizers, in PICKED
    local src="$1" c; shift
    PICKED=""
    for c in "$@"; do
        [[ -n "$c" ]] || continue
        if runs "$c" "$src" "${SAN[@]}"; then PICKED="$c"; return 0; fi
    done
    return 1
}
plain() {  # the same without the sanitizers
    local src="$1" c; shift
    PICKED=""
    for c in "$@"; do
        [[ -n "$c" ]] || continue
        if runs "$c" "$src"; then PICKED="$c"; return 0; fi
    done
    return 1
}
unsanitized() {   # $1: compiler -> a wrapper that leaves the sanitizer flags out, in PICKED
    local w="$TMP/nosan-$(basename "$1")"
    cat > "$w" <<EOF
#!/usr/bin/env bash
args=()
for a in "\$@"; do case "\$a" in -fsanitize=*) ;; *) args+=("\$a") ;; esac; done
exec "$1" "\${args[@]}"
EOF
    chmod +x "$w"
    PICKED="$w"
}
C_CANDS=("${CC:-}" cc gcc clang "$LLVM_DIR/bin/clang")
CXX_CANDS=("${CXX:-}" c++ g++ clang++ "$LLVM_DIR/bin/clang++")
SANITIZED=1
if pick "$TMP/t.c" "${C_CANDS[@]}"; then HOST_CC="$PICKED"
elif plain "$TMP/t.c" "${C_CANDS[@]}"; then SANITIZED=0; unsanitized "$PICKED"; HOST_CC="$PICKED"
else HOST_CC=""; fi
if pick "$TMP/t.cpp" "${CXX_CANDS[@]}"; then HOST_CXX="$PICKED"
elif plain "$TMP/t.cpp" "${CXX_CANDS[@]}"; then SANITIZED=0; unsanitized "$PICKED"; HOST_CXX="$PICKED"
else HOST_CXX=""; fi
if [[ -z "$HOST_CC" || -z "$HOST_CXX" ]]; then
    # not this revision's doing, so not a failure: said plainly, and the build goes on
    note "the host tests could NOT run: no working C and C++ compiler here (tried cc gcc clang, c++ g++ clang++, $LLVM_DIR/bin)"
else
    echo "  compilers: $HOST_CC, $HOST_CXX$( (( SANITIZED )) || echo ' - without ASan/UBSan: this host lacks their runtime')"
    (( SANITIZED )) || note "the host tests ran without ASan/UBSan (this host's compilers lack the runtime)"
    # name:arguments - every host test that needs neither a server nor the console
    TESTS=(adrift: avcsps: fileio: fresh: friends: hall: home_sections: indexers: input: jelly: keephttp: lateskip: letters: livecushion: liveoutage:
           pace: rangeio: remuxauto: "routes:$BASE_0_9_0" sound: subsymbols: theme: transcodewhy: vdecroom:)
    export JELLY5_TEST_OBJECTS="$TMP/objects"   # what the four of the places behind the pages all need is compiled once
    for t in "${TESTS[@]}"; do
        name="${t%%:*}"; arg="${t#*:}"
        out="$LOGS/check-$name.log"
        # the Jellyfin requests are compared with 0.9.0's: a clone of one branch, or a shallow one, may lack it
        if [[ "$name" == routes ]] && ! git cat-file -e "$BASE_0_9_0^{commit}" 2>/dev/null; then
            note "routes: not run (this clone does not have 0.9.0, $BASE_0_9_0, to compare with)"
            continue
        fi
        start=$SECONDS
        # LOOSE_TIMES: how fast a busy shared host is says nothing about the code
        CC="$HOST_CC" CXX="$HOST_CXX" LOOSE_TIMES=1 "${NICE[@]}" bash "app/tests/host/$name.sh" ${arg:+"$arg"} > "$out" 2>&1
        case $? in
        0) pass "$name ($((SECONDS - start)) s)" ;;
        77) note "$(tail -1 "$out")" ;;
        *)
            fail "$name - the end of $out:"
            tail -15 "$out" | sed 's/^/        /'
            ;;
        esac
    done
    # these talk to a Jellyfin server (.env.local); seerr and livetv can write to it
    note "not run: run.sh, livetv.sh, seerr.sh, subsync.sh (they need a server; none is touched here)"
fi

TESTS_FAILED=$FAILED

# ---- 2. the build ---------------------------------------------------------------------------
ZIP=""
case "$BUILD_MODE" in
shared)
    log "2/3 the PS5 build (scripts/build-on-shared-host.sh)"
    if DIAG="$DIAG" bash scripts/build-on-shared-host.sh; then
        ZIP="$HOME/Jelly5-IPTV-$rev$([[ "$DIAG" == 1 ]] && echo -diag).zip"
        pass "the build"
    else
        fail "the build (above; logs in $LOGS)"
    fi
    ;;
plain)
    log "2/3 the PS5 build (app/scripts/build.sh --release)"
    if (
        eval "$(scripts/setup-toolchain.sh --env)" || exit 1
        if [[ "$DIAG" == 1 ]]; then export JELLY5_AVDIAG=1; else unset JELLY5_AVDIAG; fi
        cd app && "${NICE[@]}" scripts/build.sh --release > "$LOGS/build.log" 2>&1
    ); then
        ZIP="$(ls -t app/build/app/Jelly5-*.zip 2>/dev/null | head -1)"
        pass "the build"
    else
        tail -30 "$LOGS/build.log"
        fail "the build (above; the whole log: $LOGS/build.log)"
    fi
    ;;
0) log "2/3 no build asked for: checking the last one" ;;
*) log "2/3 BUILD=$BUILD_MODE is not a way to build (shared, plain, 0): nothing built"; fail "BUILD=$BUILD_MODE" ;;
esac

# ---- 3. the built app -----------------------------------------------------------------------
log "3/3 the built app"
ELF="app/build/llvm-pie.elf"
CLOG="app/build/compile.log"
if [[ ! -f "$ELF" || ! -f "$CLOG" ]]; then
    fail "no built app to check ($ELF, $CLOG)"
else
    # 3a. is it this code? No tracked source may be newer than the app.
    newer="$(git ls-files -z -- app/src app/engine 2>/dev/null |
             xargs -0 -r sh -c 'for f; do [ "$f" -nt "$0" ] && echo "$f"; done' "$ELF" | head -5)"
    if [[ -n "$newer" ]]; then
        fail "the app is older than its sources (build again): $(echo "$newer" | tr '\n' ' ')"
    else
        pass "the app is newer than every source file"
    fi

    # 3b. warnings: those the build has always had (0.9.0's own, in the vendored engine and third
    # parties) are known; any other is shown, to be looked at (another compiler has others).
    KNOWN=(
        "engine/addons/src/cJSON.c: "
        "third_party/"
        "engine/media/src/evo_audio_out.c: unused function 'audio_float_to_s16'"
        "engine/media/src/evo_audio_out.c: unused function 'audio_get_sample'"
        "engine/media/src/evo_playback.c: unused variable 'frame_ms'"
        "engine/media/src/evo_playback.c: variable 'next_ms' set but not used"
        "engine/media/src/evo_speaker_cal.c: variable length array folded"
        "engine/media/src/evo_subtitle.c: unused function 'prospero_subtitle_cycle_track'"
    )
    grep -a 'warning:' "$CLOG" | sed -E 's#^.*/app/##; s#^\./##; s#:[0-9]+:[0-9]+: warning: #: #' | sort -u > "$TMP/warn.all"
    : > "$TMP/warn.new"
    while IFS= read -r w; do
        known=0
        for k in "${KNOWN[@]}"; do [[ "$w" == "$k"* ]] && { known=1; break; }; done
        (( known )) || printf '%s\n' "$w" >> "$TMP/warn.new"
    done < "$TMP/warn.all"
    total="$(grep -a -c 'warning:' "$CLOG" || true)"
    if [[ ! -s "$TMP/warn.new" ]]; then
        pass "warnings: $total, all of them the ones 0.9.0's own code has"
    else
        ours=""
        if git cat-file -e "$BASE_0_9_0^{commit}" 2>/dev/null; then
            git diff --name-only "$BASE_0_9_0" HEAD -- app | sed 's#^app/##' > "$TMP/fork.files"
            ours="$(while IFS= read -r w; do grep -qxF -- "${w%%: *}" "$TMP/fork.files" && printf '%s\n' "$w"; done < "$TMP/warn.new")"
        fi
        if [[ -n "$ours" ]]; then
            note "new warnings in files the fork changed (send them to be looked at):"
            printf '%s\n' "$ours" | sed 's/^/        /'
        else
            note "warnings the build did not have before, outside the fork's files (send them to be looked at):"
            sed 's/^/        /' "$TMP/warn.new"
        fi
    fi

    # 3c. kernel imports: libkernel.sprx, never the WebKit or system kernel stubs
    READELF="$(command -v llvm-readelf 2>/dev/null || true)"
    [[ -n "$READELF" ]] || { [[ -x "$LLVM_DIR/bin/llvm-readelf" ]] && READELF="$LLVM_DIR/bin/llvm-readelf"; }
    [[ -n "$READELF" ]] || READELF="$( (eval "$(scripts/setup-toolchain.sh --env 2>/dev/null)"; command -v llvm-readelf) 2>/dev/null || true)"
    if [[ -z "$READELF" ]]; then
        fail "llvm-readelf not found: the kernel imports were not checked"
    else
        needed="$("$READELF" -d "$ELF" 2>/dev/null | grep NEEDED || true)"
        if ! grep -q 'libkernel\.sprx' <<<"$needed"; then
            fail "the app does not import libkernel.sprx"
        elif grep -qE 'libkernel_|PosixForWebKit' <<<"$needed"; then
            fail "the app imports a WebKit or system kernel stub: $(grep -E 'libkernel_|PosixForWebKit' <<<"$needed" | tr -s ' ' | tr '\n' ' ')"
        else
            pass "kernel imports: libkernel.sprx, no libkernel_web"
        fi
    fi

    # 3c+. nothing the console may lack: its loader binds that to NULL without a word, and the app ends where it is
    # called. (What only a library brings along, AV1's for one, is said and no more.)
    NM="${READELF%readelf}nm"
    [[ -n "$READELF" && -x "$NM" ]] || NM="$(command -v llvm-nm 2>/dev/null || true)"
    comm -13 <(grep -v '^#' app/scripts/console-imports.txt | sort -u) <(sort -u app/build/imports.txt) | grep -v '^nuvio_import' > "$TMP/unproven"
    find app/build/obj/src app/build/obj/engine -name '*.o' -print0 2>/dev/null | xargs -0 -r "${NM:-false}" -u 2>/dev/null | awk '$1=="U"{print $2}' | sort -u > "$TMP/ours"
    ours="$(comm -12 "$TMP/unproven" "$TMP/ours" | tr '\n' ' ')"
    if [[ ! -s "$TMP/ours" ]]; then
        note "the app's own imports could not be read (${NM:-no llvm-nm})"
    elif [[ -n "$ours" ]]; then
        fail "the app calls what no build on a console has called before: $ours(app/scripts/console-imports.txt)"
    elif [[ -s "$TMP/unproven" ]]; then
        note "a library of the app imports what no build on a console had before: $(tr '\n' ' ' < "$TMP/unproven")"
    else
        pass "the app imports nothing a console has not had before"
    fi

    # 3c++. every thread has room for what it does (JELLY5_STACKS_V1): the console gives 64 KB where a computer gives 8 MB
    OBJDUMP="${READELF%readelf}objdump"
    [[ -n "$READELF" && -x "$OBJDUMP" ]] || OBJDUMP="$(command -v llvm-objdump 2>/dev/null || true)"
    rc=0
    LLVM_OBJDUMP="$OBJDUMP" python3 app/scripts/stack-check.py "$ELF" app/src > "$TMP/stacks" 2>&1 || rc=$?
    case $rc in
    0) pass "$(tail -1 "$TMP/stacks")" ;;
    3) fail "a thread of the app has too little stack:"; sed 's/^/        /' "$TMP/stacks" | cut -c1-600 ;;
    *) note "$(tail -1 "$TMP/stacks")" ;;
    esac

    # 3d. the package: its integrity as the build's own inspection read it, and the zip
    if [[ "$BUILD_MODE" != 0 ]]; then
        if grep -a -q '^integrity: valid' "$LOGS/build.log" 2>/dev/null; then
            pass "package integrity: valid"
        else
            fail "the build's log has no 'integrity: valid' ($LOGS/build.log)"
        fi
        if [[ -n "$ZIP" && -s "$ZIP" ]] && unzip -tq "$ZIP" >/dev/null 2>&1; then
            pass "the zip opens: $ZIP"
        else
            fail "no zip that opens (${ZIP:-none})"
        fi
    fi

    # 3e. the title's parameters (CLAUDE.md: Media category, the HDR-capable attribute bit)
    if python3 - app/sce_sys/param.json <<'EOF'
import json, sys
p = json.load(open(sys.argv[1]))
bad = []
if p.get("titleId") != "PPSA99505": bad.append("titleId %r" % p.get("titleId"))
if p.get("applicationCategoryType") != 65536: bad.append("applicationCategoryType %r (Media is 65536)" % p.get("applicationCategoryType"))
if not int(p.get("attribute", 0)) & 0x20000000: bad.append("attribute 0x%x lacks 0x20000000" % int(p.get("attribute", 0)))
if bad:
    print("        " + "; ".join(bad))
    sys.exit(1)
EOF
    then pass "param.json: PPSA99505, Media category, attribute bit 0x20000000"
    else fail "param.json (above)"; fi

    # 3f. this revision's code is in the app: one log line of each untested patch (a diagnostic
    # build has the log's texts; another build has none of them to look for)
    if [[ "$DIAG" == 1 ]]; then
        MARKS=(
            "LIVEOUTAGE_V1|the server did not answer for the next"
            "LIVEOUTAGE_V1 (30 s for one outage)|and what follows are left to the demuxer"
            "LIVEDEEP_V1|P8_01c4_LIVE_START"
            "LIVEHOLD_V1|the picture starts once"
            "HWWATCH_V5|the software decoder took over in place"
            "HWWATCH_V4|decoder made afresh"
            "PICSIZE_V1|picture size from the stream"
            "AVLATE_V8|picture had settled up to"
            "AVSTART_V1|the sound clock starts there"
            "MANYCONN_V2|of them bringing"
            "MANYCONN_V2 (back to one)|several connections failed at byte"
            "VDECROOM_V1|decoder put away to make room"
            "PACE_V1|not at their refresh"
            "QUICKSTART_V1|connections from the start, as the last one from there"
            "JUMP_V1|waiting for a second of film"
            "KEEPALIVE_V1|the server took no request"
            "SAFESTART_V1|the last start did not get to its menus"
            "FRESH_V1 (the server's word)|the library changed: %d added"
            "FRESH_V1|asking for what is new"
            "USEARCH_V1|/UnwelcomedSearch/State"
            "THEMES_V1|the theme is %d now"
            "ADRIFT_V1|left alone, scene %d"
        )
        missing=""
        for m in "${MARKS[@]}"; do
            grep -a -q -F -- "${m#*|}" "$ELF" || missing+="${m%%|*}; "
        done
        if [[ -z "$missing" ]]; then
            pass "the app holds this revision's code (${#MARKS[@]} log lines found)"
        else
            fail "the app lacks: $missing- it was not built from this revision"
        fi
    fi
fi

# ---- the result -----------------------------------------------------------------------------
log "Jelly5-IPTV $rev: the result"
printf '%s\n' "${RESULTS[@]}"
if [[ -n "$ZIP" && -s "$ZIP" ]]; then
    printf '\nThe build: %s\n  sha256 %s\n' "$ZIP" "$(sha256sum "$ZIP" | cut -d' ' -f1)"
    echo "Install: close Jelly5 with the PS button first, then copy the zip's PPSA99505 folder over the one on the console."
fi
if (( FAILED )); then
    if (( FAILED == TESTS_FAILED )) && [[ -n "$ZIP" && -s "$ZIP" ]]; then
        printf '\nThe build is made and is whole. %d test(s) of its code did not pass on this host: send %s to be looked at.\n' \
            "$FAILED" "$LOGS/check.log"
    else
        printf '\n%d check(s) FAILED. Do not install this build; send %s.\n' "$FAILED" "$LOGS/check.log"
    fi
    exit 1
fi
printf '\nAll checks passed.\n'
cat <<'EOF'
What only the console can show (IPTV-PATCHES.md has each test's steps and what a pass looks like):
  - Settings, Live TV, Remux on the server: Always. A channel for 15 minutes: no rebuffers after the
    first half minute, and the server's outage or a 12 s network cut is played through.
  - Lip sync on a channel that started off (test 8), and a channel that changes picture size or
    loses the hardware decoder (test 9).
  - A film of a high bitrate that stopped to buffer (test 11): Network in the L3 panel shows several
    connections, and it plays on.
  - Something added on the server while Jelly5 is open shows by itself (test 13), and Search the
    indexers, under the keyboard in Search (test 14).
  - Settings, Theme: the six of them, the change from day to night, and each scene of When nobody is
    there (Themes and pages left alone). A film's own colours are untouched.
  - The PS VR2: the seat in Atlantis (its own list of six), menus, a channel and a wide film there.
Then send /data/evoplayer/jelly5-diag.log.
EOF
