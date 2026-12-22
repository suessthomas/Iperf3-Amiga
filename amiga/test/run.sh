#!/bin/bash
# Own copy of the fsuae_run.sh pattern for smb2fs tests (separate work dir, bsdsocket emulation on).
# usage: run.sh "commands" [seconds]   (commands run in MTest:, results to MTest:r/)
set -euo pipefail
CMDS="${1:?commands}"; SECS="${2:-300}"
W=$(cd "$(dirname "$0")" && pwd); F=$W/emu
KICKDIR=$HOME/FS-UAE/Kickstarts
if pgrep -x fs-uae >/dev/null || pgrep -x winuae >/dev/null; then echo "an emulator is already running" >&2; exit 1; fi
mkdir -p "$F/base/Kickstarts" "$F/mt/r"
if [ ! -f "$F/os.hdf" ]; then
    cp "$HOME/FS-UAE/Hard Drives/OS32_030.hdf" "$F/os.hdf"
    printf 'If EXISTS MTest:cmd.script\n  CD MTest:\n  Execute MTest:cmd.script\n  echo DONE >MTest:done.txt\nEndIf\n' > "$F/hook.txt"
    docker run --rm -v "$F":/f -v "$W/../dl/fsb/filesysbox/Libs":/l:ro -u "$(id -u):$(id -g)" sacredbanana/amiga-compiler:m68k-amigaos sh -c \
        'xdftool /f/os.hdf read s/user-startup /f/us.txt && cat /f/hook.txt >> /f/us.txt && xdftool /f/os.hdf delete s/user-startup && xdftool /f/os.hdf write /f/us.txt s/user-startup && cp /l/filesysbox.library.060 /f/fsb && xdftool /f/os.hdf write /f/fsb libs/filesysbox.library' >/dev/null
fi
[ -f "$KICKDIR/picasso_iv_flash.rom" ] && cp "$KICKDIR/picasso_iv_flash.rom" "$F/base/Kickstarts/"
if [ "${CPU:-68060}" = 68030 ]; then CPUCFG="cpu = 68030"; else CPUCFG=$(printf 'cpu = 68060\nuae_cpu_speed = max\nuae_cpu_throttle = -250\njit_compiler = 0'); fi
printf 'FailAt 21\n%s\n' "$CMDS" > "$F/mt/cmd.script"
rm -f "$F/mt/done.txt"
cat > "$F/run.fs-uae" <<EOT
[fs-uae]
amiga_model = A3000
kickstart_file = $KICKDIR/A3000.47.115.rom
$CPUCFG
chip_memory = 2048
fast_memory = 8192
graphics_card = picasso-iv-z3
graphics_card_memory = 4096
bsdsocket_library = 1
serial_port = $F/serial.txt
hard_drive_0 = $F/os.hdf
hard_drive_1 = $F/mt
hard_drive_1_label = MTest
fullscreen = 0
EOT
fs-uae --base_dir="$F/base" "$F/run.fs-uae" > "$F/fs-uae.log" 2>&1 & P=$!
for i in $(seq 1 "$SECS"); do [ -f "$F/mt/done.txt" ] && break; kill -0 $P 2>/dev/null || break; sleep 1; done
kill $P 2>/dev/null; sleep 2; kill -9 $P 2>/dev/null || true
[ -f "$F/mt/done.txt" ] && echo "done after $i s" || { echo "not done after $i s"; exit 1; }
