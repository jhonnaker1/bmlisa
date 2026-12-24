#!/bin/bash
#
# run_tests.sh
#
# BMA800XL - A bare metal Atari 800XL emulator for Raspberry Pi
# Copyright (C) 2026 aminch <https://github.com/aminch>
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.
#
# Modified for BMApple2 and BMLisa.
#
# Runs the emulator port on the PC (see host_sim.c) through a set of
# scripted tests and checks the results.
#
#   tools/hostsim/run_tests.sh
#   BMLISA_ROMS=/path/to/roms tools/hostsim/run_tests.sh
#   BMLISA_ROMS=... BMLISA_LOS=los.zip BMLISA_WORKSHOP=ws.zip \
#       BMLISA_MACWORKS=mw.zip BMLISA_XENIX=xenix.zip BMLISA_XENIX_BOOT=boot.dc42 \
#       BMLISA_FLOPPY=disk.image tools/hostsim/run_tests.sh
#
# The Lisa's ROMs and software are Apple's, so none are shipped and the
# tests need yours: BMLISA_ROMS is a folder with 341-0175-h, 341-0176-h and
# vidstate.rom (as the SD card's roms folder); BMLISA_LOS, BMLISA_WORKSHOP
# and BMLISA_MACWORKS are ProFile hard disk images with the Lisa Office
# System, the Workshop, MacWorks XL and Xenix installed (BMLISA_XENIX_BOOT
# is Xenix's boot floppy) (profile.raw, or a zip holding one: each test
# gets a copy, so they are never written to); BMLISA_FLOPPY is a Disk Copy
# 4.2 floppy image. Tests whose files aren't given are skipped. Output,
# including screenshots (.ppm), goes to tools/hostsim/out/.
#

set -u

HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$HERE/out
SIM=$HERE/build/bmlisa_sim
ROMS=${BMLISA_ROMS:-}
LOS=${BMLISA_LOS:-}
WORKSHOP=${BMLISA_WORKSHOP:-}
MACWORKS=${BMLISA_MACWORKS:-}
XENIX=${BMLISA_XENIX:-}
XENIX_BOOT=${BMLISA_XENIX_BOOT:-}
FLOPPY=${BMLISA_FLOPPY:-}

make -s -C "$HERE" -j"$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)" || exit 1

# Everything from the last run, but live.sh's SD card (out/live).
mkdir -p "$OUT"
find "$OUT" -mindepth 1 -maxdepth 1 ! -name live -exec rm -rf {} +

FAILED=0
SKIPPED=0
pass() { echo "PASS  $1"; }
fail() { echo "FAIL  $1: $2"; FAILED=$((FAILED + 1)); }
skip() { echo "SKIP  $1: $2"; SKIPPED=$((SKIPPED + 1)); }

# card NAME [HARD_DISK]: out/NAME, a stand-in SD card with copies of the
# ROMs and a copy of HARD_DISK (profile.raw, or a zip holding one) as
# disks/profile.raw.
card() {
    local name=$1 disk=${2:-} f
    mkdir -p "$OUT/$name/roms" "$OUT/$name/disks"
    if [ -n "$ROMS" ]; then
        for f in 341-0175-h 341-0176-h L175REVC.bin L176REVC.bin vidstate.rom; do
            [ -f "$ROMS/$f" ] && cp "$ROMS/$f" "$OUT/$name/roms/"
        done
    fi
    case "$disk" in
    "") ;;
    *.zip) unzip -q -o -j "$disk" '*profile.raw' -d "$OUT/$name/disks" ;;
    *) cp "$disk" "$OUT/$name/disks/profile.raw" ;;
    esac
}

# run NAME REFRESH CMDLINE SCRIPT: runs the simulator in out/NAME.
run() {
    local name=$1 refresh=$2 cmdline=$3 script=$4
    (cd "$OUT/$name" && printf "$script" | BMLISA_REFRESH=$refresh \
        BMLISA_CMDLINE="root=. $cmdline" perl -e 'alarm 900; exec @ARGV' "$SIM" \
        > log.txt 2>&1)
}

# check_log NAME REGEX MESSAGE: the log must contain REGEX
check_log() {
    if grep -Eq "$2" "$OUT/$1/log.txt"; then
        pass "$1: $3"
    else
        fail "$1" "$3 (see out/$1/log.txt)"
    fi
}

# no_log NAME REGEX MESSAGE: the log must not contain REGEX
no_log() {
    if grep -Eq "$2" "$OUT/$1/log.txt"; then
        fail "$1" "$3 (see out/$1/log.txt)"
    else
        pass "$1: $3"
    fi
}

# same NAME A B / differ NAME A B: compare two screenshots of out/NAME.
same() {
    if [ -f "$OUT/$1/$2.ppm" ] && [ -f "$OUT/$1/$3.ppm" ] && cmp -s "$OUT/$1/$2.ppm" "$OUT/$1/$3.ppm"; then
        pass "$1: $2 and $3 are the same"
    else
        fail "$1" "$2 and $3 differ"
    fi
}
differ() {
    if [ -f "$OUT/$1/$2.ppm" ] && [ -f "$OUT/$1/$3.ppm" ] && ! cmp -s "$OUT/$1/$2.ppm" "$OUT/$1/$3.ppm"; then
        pass "$1: $2 and $3 differ"
    else
        fail "$1" "$2 and $3 should differ"
    fi
}

# has_colour NAME FILE R G B MESSAGE: the screenshot has a pixel of that colour
has_colour() {
    if python3 - "$OUT/$1/$2.ppm" "$3" "$4" "$5" <<'EOF'
import sys
data = open(sys.argv[1], 'rb').read()
fields, pos = [], 0
while len(fields) < 4:
    while data[pos:pos + 1].isspace():
        pos += 1
    end = pos
    while not data[end:end + 1].isspace():
        end += 1
    fields.append(data[pos:end])
    pos = end
pixels = data[pos + 1:]
want = bytes(int(v) for v in sys.argv[2:5])
sys.exit(0 if any(pixels[i:i + 3] == want for i in range(0, len(pixels), 3)) else 1)
EOF
    then
        pass "$1: $6"
    else
        fail "$1" "$6 (no $3,$4,$5 pixel in $2.ppm)"
    fi
}

# ---- No ROMs ------------------------------------------------------------------

ROMS_GIVEN=$ROMS
ROMS=
card noroms
run noroms 60 "" "120 shot screen.ppm\n130 quit\n"
check_log noroms "no Lisa ROMs in roms/" "says the ROMs are missing"
ROMS=$ROMS_GIVEN

if [ -z "$ROMS" ] || [ ! -f "$ROMS/341-0175-h" ]; then
    skip "lisa" "set BMLISA_ROMS to a folder with the Lisa 2's ROMs to test the Lisa"
    echo
    echo "$FAILED failed, $SKIPPED skipped"
    [ $FAILED -eq 0 ]
    exit
fi

# ---- A new card: a blank hard disk is made, the boot ROM runs -----------------

card blank
run blank 60 "" "30 shot start.ppm\n600 shot rom.ppm\n610 quit\n"
check_log blank "made a blank hard disk" "makes a blank hard disk"
if [ "$(wc -c < "$OUT/blank/disks/profile.raw" | tr -d ' ')" = "10350592" ]; then
    pass "blank: the blank hard disk is 10 MB (19456 blocks of 532 bytes)"
else
    fail "blank" "the blank hard disk is the wrong size"
fi
check_log blank "Lisa 2, ROMs 341-0175-h" "starts the Lisa 2"
differ blank start rom
has_colour blank rom 255 255 255 "the boot ROM draws its screen"
no_log blank "stopped" "the Lisa runs"

# No hard disk (ejected in the menu: harddisk=none): no blank one is made,
# and the boot ROM finds no ProFile.
card nohd
run nohd 60 "harddisk=none" "1800 shot rom.ppm\n1810 quit\n"
check_log nohd "no hard disk" "starts with no hard disk"
no_log nohd "stopped" "the Lisa runs without one"
if [ ! -e "$OUT/nohd/disks/profile.raw" ]; then
    pass "nohd: no blank hard disk made"
else
    fail "nohd" "a blank hard disk was made"
fi
has_colour nohd rom 255 255 255 "the boot ROM draws its screen"

# USB sticks: stick 1 is the folder usb/. The card's top folder lists it as
# USB: while it is in (fswrap.c, as on the Pi), and /USB:/x is the stick's
# x. A hard disk on the stick is used; pulling the stick out unplugs it, and
# bmlisa.cfg keeps it for the next boot.
card usbsticks
mkdir -p "$OUT/usbsticks/usb/lisa"
head -c 10350592 /dev/zero > "$OUT/usbsticks/usb/hd.raw"
printf '# BMLisa settings\n' > "$OUT/usbsticks/bmlisa.cfg"
BMLISA_USB=1 run usbsticks 60 "harddisk=usb/hd.raw" "100 ls .\n101 stat ./USB:\n102 stat ./USB:/hd.raw\n103 ls ./USB:/\n104 stat ./USB2:\n300 usb 1 0\n360 ls .\n361 stat ./USB:\n400 quit\n"
check_log usbsticks "hard disk .*usb/hd\\.raw" "a hard disk on the stick is used"
check_log usbsticks "ls \\.:.* USB:" "the card's top folder lists the stick as USB:"
check_log usbsticks "stat \\./USB:: dir" "USB: is a folder"
check_log usbsticks "stat \\./USB:/hd\\.raw: file" "and /USB:/hd.raw the stick's file"
check_log usbsticks "ls \\./USB:/:.* lisa" "USB: lists the stick's files"
check_log usbsticks "stat \\./USB2:: missing" "USB2:, with no second stick, isn't there"
check_log usbsticks "USB stick USB: removed: 1 ejected" "pulling the stick out unplugs its hard disk"
check_log usbsticks "frame 361: stat \\./USB:: missing" "and USB: is gone"
no_log usbsticks "stopped" "the Lisa runs on"
if ! grep -q "^harddisk=none" "$OUT/usbsticks/bmlisa.cfg"; then
    pass "usbsticks: the stick's hard disk is kept for the next boot"
else
    fail usbsticks "pulling the stick out saved harddisk=none"
fi

# Wi-Fi settings keep the key (from BMApple2): wpa_supplicant.conf with a
# key worked out from the password (64 hex digits, not in quotes), then one
# with a password that has a " in it. Menu (F12), Network (nine down),
# Wi-Fi Country (four down), Return twice: the country is saved again, and
# the key must be written back as it was.
wifi_keys() {
    local f=120 k script=""
    for k in 69 81 81 81 81 81 81 81 81 81 40 81 81 81 81 40 40; do
        script="$script$f key $k 1\n$((f + 1)) key $k 0\n"
        f=$((f + 10))
    done
    printf '%s' "${script}400 quit\n"
}
HEXKEY=0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef
card wifihex
card wifiquote
printf '# original\ncountry=GB\n\nnetwork={\n\tssid="home"\n\tpsk=%s\n\tkey_mgmt=WPA-PSK\n}\n' "$HEXKEY" > "$OUT/wifihex/wpa_supplicant.conf"
printf '# original\ncountry=GB\n\nnetwork={\n\tssid="home"\n\tpsk="say "hi" 123"\n\tkey_mgmt=WPA-PSK\n}\n' > "$OUT/wifiquote/wpa_supplicant.conf"
run wifihex 60 "" "$(wifi_keys)"
run wifiquote 60 "" "$(wifi_keys)"
for name in wifihex wifiquote; do
    if grep -q '^# original' "$OUT/$name/wpa_supplicant.conf"; then
        fail $name "wpa_supplicant.conf wasn't written again (the menu keys missed)"
    fi
done
if grep -q "^	psk=$HEXKEY\$" "$OUT/wifihex/wpa_supplicant.conf" && \
   grep -q '^country=GB' "$OUT/wifihex/wpa_supplicant.conf"; then
    pass "wifihex: a 64-digit key is written back whole, without quotes"
else
    fail wifihex "the key was changed (see out/wifihex/wpa_supplicant.conf)"
fi
if grep -q '^	psk="say "hi" 123"$' "$OUT/wifiquote/wpa_supplicant.conf"; then
    pass "wifiquote: a password with a \" in it is written back whole"
else
    fail wifiquote "the password was changed (see out/wifiquote/wpa_supplicant.conf)"
fi

# Caps Lock locks down on the Lisa: each press turns it on or off, with the
# keyboard's light.
card capslock
run capslock 60 "" "300 key 57 1\n302 key 57 0\n320 key 57 1\n322 key 57 0\n340 quit\n"
check_log capslock "frame 300: Caps Lock light on" "the first press lights Caps Lock"
check_log capslock "frame 320: Caps Lock light off" "the second puts it out"

# A hard disk image of the wrong size isn't used (the Lisa only showed its
# error 84 for it).
card wrongsize
head -c 100000 /dev/zero > "$OUT/wrongsize/disks/profile.raw"
run wrongsize 60 "" "120 quit\n"
check_log wrongsize "isn't a ProFile image" "a hard disk of the wrong size is refused"

# LisaEm's hard disks (Disk Copy 4.2: data, then tags, the blocks
# interleaved): disks/profile.dc42 is used when there is no profile.raw.
# tools/hostsim/dc42.py makes one from a raw image (blank here).
card lisaem
head -c 10350592 /dev/zero > "$OUT/lisaem/blank.raw"
python3 "$HERE/dc42.py" "$OUT/lisaem/blank.raw" "$OUT/lisaem/disks/profile.dc42"
rm "$OUT/lisaem/blank.raw"
run lisaem 60 "" "600 shot rom.ppm\n610 quit\n"
check_log lisaem "hard disk \\./disks/profile\\.dc42" "uses LisaEm's disks/profile.dc42"
no_log lisaem "isn't a ProFile image|stopped" "the Lisa runs from it"
if [ ! -e "$OUT/lisaem/disks/profile.raw" ]; then
    pass "lisaem: no profile.raw made beside it"
else
    fail "lisaem" "a blank profile.raw was made"
fi

# The parameter memory (the Lisa's battery-backed settings) is read from
# bmlisa.pram at start, and isn't written while it doesn't change.
card pram
printf 'BMLisa test parameter memory: 64 bytes of settings..............' > "$OUT/pram/bmlisa.pram"
cp "$OUT/pram/bmlisa.pram" "$OUT/pram/pram.before"
run pram 60 "" "600 quit\n"
check_log pram "parameter memory from \\./bmlisa\\.pram" "reads the parameter memory"
if cmp -s "$OUT/pram/bmlisa.pram" "$OUT/pram/pram.before"; then
    pass "pram: left as it was"
else
    fail "pram" "bmlisa.pram changed"
fi
# One of the wrong size isn't used, nor written over while the settings
# don't change.
card pram_short
printf 'too short' > "$OUT/pram_short/bmlisa.pram"
run pram_short 60 "" "600 quit\n"
check_log pram_short "isn't 64 bytes: not used" "a parameter memory of the wrong size isn't used"
if [ "$(cat "$OUT/pram_short/bmlisa.pram")" = "too short" ]; then
    pass "pram_short: left as it was"
else
    fail "pram_short" "bmlisa.pram written over"
fi

# The monitor: green.
card green
run green 60 "monitor=green" "600 shot rom.ppm\n610 quit\n"
has_colour green rom 49 255 49 "a green screen with monitor=green"

# The menu opens (F12) and closes (Esc); the Lisa then goes on.
card menu
run menu 60 "" "300 key 69 1\n302 key 69 0\n340 shot menu.ppm\n360 key 41 1\n362 key 41 0\n400 shot after.ppm\n410 quit\n"
has_colour menu menu 255 129 0 "the menu shows its selection bar"
differ menu menu after

# ---- Screen captures, web UI requests, profiles, the clock, the updater --------

ROOT=$(cd "$HERE/../.." && pwd)
F12=69 ENTER=40 ESC=41 DOWN=81 UP=82 PGDN=78
# key USAGE FRAME: pressed for two frames (for the script)
key() { printf '%d key %d 1\\n%d key %d 0\\n' "$2" "$1" $(($2 + 2)) "$1"; }
# downs N FRAME: the down arrow N times, 5 frames apart
downs() { local i; for ((i = 0; i < $1; i++)); do key $DOWN $(($2 + i * 5)); done; }
# job FRAME JOB...: a web UI request, and its answer ten frames later
job() { printf '%d job %s\\n%d job-result\\n' "$1" "$2" $(($1 + 10)); }
# check_file NAME FILE REGEX MESSAGE: a file of out/NAME has a line with REGEX
check_file() {
    if grep -Eq "$3" "$OUT/$1/$2" 2>/dev/null; then
        pass "$1: $4"
    else
        fail "$1" "$4 (see out/$1/$2)"
    fi
}
# floppy FILE BYTE: a 400K Disk Copy 4.2 image full of BYTE
floppy() {
    python3 - "$1" "$2" <<'EOF'
import struct, sys
fill = bytes([int(sys.argv[2])])
head = bytes([4]) + b'test'.ljust(63, b'\0') + struct.pack('>IIII', 409600, 9600, 0, 0) + b'\0\2\1\0'
open(sys.argv[1], 'wb').write(head + fill * 409600 + fill * 9600)
EOF
}

# Shift+F12 and the web UI's button: the PNG is the Lisa's screen.
card capture
mkdir -p "$OUT/capture/screencaptures"
echo other > "$OUT/capture/screencaptures/000007-other.png"
run capture 60 "monitor=green" "590 shot a.ppm\n600 key 225 1\n602 key $F12 1\n602 shot b.ppm\n603 shot c.ppm\n604 shot d.ppm\n604 key $F12 0\n606 key 225 0\n700 capture\n700 capture-result\n700 capture\n720 capture-result\n$(key $F12 730)750 shot menu.ppm\n751 capture\n760 capture-result\n$(key $ESC 770)800 quit\n"
check_log capture "screencaptures/000008-lisa2\.png" "Shift+F12: numbered after the highest there"
check_log capture "capture result: pending" "the web UI waits for the file"
check_log capture "capture: busy" "one web UI request at a time"
check_log capture "capture result: saved 000009-lisa2\.png" "the web UI gets the name"
check_log capture "capture result: failed" "none while the menu is open"
if [ "$(cat "$OUT/capture/screencaptures/000007-other.png")" = other ]; then
    pass "capture: files there are left alone"
else
    fail capture "a file there was overwritten"
fi
# The simulator's screenshots have each line twice, in 5, 6 and 5 bits.
if python3 - "$OUT/capture/screencaptures/000008-lisa2.png" "$OUT"/capture/[abcd].ppm <<'EOF'
import struct, sys, zlib
d = open(sys.argv[1], 'rb').read()
assert d[:8] == b'\x89PNG\r\n\x1a\n'
at, chunks = 8, {}
while at < len(d):
    n, kind = struct.unpack('>I4s', d[at:at + 8])
    body = d[at + 8:at + 8 + n]
    assert struct.unpack('>I', d[at + 8 + n:at + 12 + n])[0] == zlib.crc32(kind + body)
    chunks[kind] = chunks.get(kind, b'') + body
    at += 12 + n
assert kind == b'IEND'
assert struct.unpack('>IIBB', chunks[b'IHDR'][:10]) == (720, 364, 1, 3)
x, y, unit = struct.unpack('>IIB', chunks[b'pHYs'])
assert unit == 0 and abs((720 / x) / (364 / y) - 4 / 3) < 1e-9
raw, pal = zlib.decompress(chunks[b'IDAT']), chunks[b'PLTE']
assert len(raw) == 364 * 91 and pal == bytes((0x33, 0xff, 0x33, 0, 0, 0))
def is_shot(path):
    _, size, _, frame = open(path, 'rb').read().split(b'\n', 3)
    if size != b'720 728':
        return False
    for line in range(364 - 28):          # not the last ones: the message
        row = raw[line * 91 + 1:line * 91 + 91]
        assert raw[line * 91] == 0
        for px in range(720):
            black = row[px >> 3] >> (7 - (px & 7)) & 1
            if (frame[(line * 2 * 720 + px) * 3 + 1] == 0) != (black == 1):
                return False
    return True
assert any(is_shot(path) for path in sys.argv[2:])
EOF
then
    pass "capture: the PNG is the Lisa's screen, green, 4:3"
else
    fail capture "000008-lisa2.png isn't the Lisa's screen"
fi

# Disks from the web UI.
card webdisks
floppy "$OUT/webdisks/disks/one.dc42" 1
floppy "$OUT/webdisks/disks/two.image" 2
head -c 5175296 /dev/zero > "$OUT/webdisks/disks/five.raw"
head -c 10350592 /dev/zero > "$OUT/webdisks/disks/blank.raw"
python3 "$HERE/dc42.py" "$OUT/webdisks/disks/blank.raw" "$OUT/webdisks/disks/lisaem.dc42"
rm "$OUT/webdisks/disks/blank.raw"
echo junk > "$OUT/webdisks/disks/junk.dc42"
head -c 100000 /dev/zero > "$OUT/webdisks/disks/zeros.dc42"
run webdisks 60 "" "$(job 200 'media')$(job 220 'insert f0 | ./disks/one.dc42')$(job 240 'media')$(job 260 'insert f0 | ./disks/junk.dc42')$(job 280 'insert f0 | ./disks/zeros.dc42')$(job 300 'insert f0 | ./disks/lisaem.dc42')$(job 320 'insert hd | ./disks/two.image')$(job 340 'insert f1 | ./disks/two.image')$(job 360 'insert hd | ././disks//PROFILE.raw')$(job 380 'media')$(job 400 'insert f0 | ./disks/two.image')$(job 420 'eject f0')$(job 440 'eject f0')$(job 460 'insert hd | ./disks/five.raw')$(job 480 'insert hd | ./disks/lisaem.dc42')$(job 500 'media')$(job 520 'eject hd')$(job 540 'media')$(key $F12 560)$(printf '580 job eject f0\\n584 job-result\\n600 job-result\\n')620 shot closed.ppm\n630 quit\n"
at() { grep -A1000 "$2" "$OUT/$1/log.txt" | grep 'job result' | head -1; }
check_log webdisks '"id":"f0","name":"Floppy","kind":"floppy","inserted":false' "lists the empty floppy drive"
check_log webdisks '"id":"hd","name":"Hard Disk","kind":"hard","inserted":true,"image":"\./disks/profile.raw"' "and the hard disk"
check_log webdisks '"inserted":true,"image":"\./disks/one.dc42"' "puts a floppy in"
check_log webdisks "job result: 409 It isn't a floppy image" "refuses a file that isn't an image"
check_log webdisks "job result: 409 It is a hard disk image" "a hard disk isn't put in the floppy drive"
check_log webdisks "job result: 409 It isn't a ProFile" "nor a floppy used as the hard disk"
check_log webdisks "job result: 400 There is no such drive" "a Lisa 2 has no second floppy drive"
check_log webdisks "job result: 409 It is already in: Hard Disk" "an image goes in one drive only"
check_log webdisks '"image":"\./disks/lisaem.dc42"' "changes the hard disk to a LisaEm one"
check_log webdisks "job result: 409 There is nothing in it" "ejects, and says when there is nothing to"
check_log webdisks "hard disk ejected" "ejects the hard disk"
no_log webdisks "stopped" "the Lisa runs on"
check_file webdisks bmlisa.cfg "^harddisk=none" "the choice of hard disk is kept"
if [ "$(grep -c '"image":"./disks/one.dc42"' "$OUT/webdisks/log.txt")" = 2 ]; then
    pass "webdisks: the floppy that is in stays when another is refused"
else
    fail webdisks "a refused image took the floppy out"
fi
if [ "$(grep 'job result' "$OUT/webdisks/log.txt" | tail -2 | grep -c 'job result: 409')" -ge 1 ]; then
    pass "webdisks: the menu closes for a request"
else
    fail webdisks "a request with the menu open got no answer"
fi

# Profiles: the Lisa as it is, then back, then one for each other hard disk.
card profiles
head -c 5175296 /dev/zero > "$OUT/profiles/disks/xenix.raw"
floppy "$OUT/profiles/disks/boot.dc42" 3
python3 -c "import sys; sys.stdout.buffer.write(bytes(range(64)))" > "$OUT/profiles/bmlisa.pram"
cp "$OUT/profiles/bmlisa.pram" "$OUT/profiles/pram.before"
run profiles 60 "" "$(job 200 'insert f0 | ./disks/boot.dc42')$(job 220 'create Office System')$(job 240 'profiles')$(job 260 'insert hd | ./disks/xenix.raw')$(job 280 'switch main')$(job 300 'media')$(job 320 'disks')$(job 340 'disks')$(job 360 'profiles')$(job 380 'switch office-system')$(job 400 'media')$(job 420 'delete office-system')$(job 440 'rename office-system | Xenix')$(job 460 'delete main')$(job 480 'switch main')$(job 500 'delete office-system')$(job 520 'switch office-system')$(job 540 'create  ')1200 shot rom.ppm\n1210 quit\n"
check_log profiles '"running":"office-system"' "a new profile is the one running"
check_log profiles '"name":"Office System","machine":"Lisa 2","tags":\[\],"disks":\[\{"drive":"Hard disk","image":"xenix.raw"\},\{"drive":"Floppy","image":"boot.dc42"\}\]' "with its hard disk and floppy"
check_log profiles "job result: 200 .*\"f0\".*\"inserted\":false.*disks/profile\.raw" "Main keeps its own disks"
check_log profiles "job result: 200 .*boot\.dc42.*disks/xenix\.raw" "back in the profile: its floppy and hard disk"
check_log profiles "job result: 200 Every hard disk image .* has a profile already" "no profile for a disk that has one"
check_log profiles "job result: 409 The running profile can't be deleted" "the running one isn't deleted"
check_log profiles "job result: 409 Main can't be deleted" "nor Main"
check_log profiles "job result: 409 There is no such profile" "a deleted one is gone"
no_log profiles "stopped" "the Lisa runs on"
has_colour profiles rom 255 255 255 "the boot ROM runs after the changes"
if [ ! -e "$OUT/profiles/profiles/office-system" ] && [ -e "$OUT/profiles/disks/xenix.raw" ]; then
    pass "profiles: its folder is deleted, its disks are kept"
else
    fail profiles "the deleted profile's folder is there, or its disk isn't"
fi
if cmp -s "$OUT/profiles/bmlisa.pram" "$OUT/profiles/pram.before"; then
    pass "profiles: Main's parameter memory is kept"
else
    fail profiles "Main's bmlisa.pram changed"
fi

# Each with its own parameter memory, at the next boot too; one for each hard
# disk; one whose hard disk has gone starts without, with the menu there.
card profileboot
head -c 5175296 /dev/zero > "$OUT/profileboot/disks/Workshop 3.0.raw"
head -c 5000 /dev/zero > "$OUT/profileboot/disks/other.raw"
cp "$OUT/profileboot/disks/Workshop 3.0.raw" "$OUT/profileboot/disks/twin.raw"
python3 "$HERE/dc42.py" "$OUT/profileboot/disks/twin.raw" "$OUT/profileboot/disks/twin.dc42"
mkdir -p "$OUT/profileboot/profiles/xenix" "$OUT/profileboot/profiles/gone"
printf 'profile=xenix\n' > "$OUT/profileboot/profiles/active.txt"
printf 'name=SCO Xenix\n' > "$OUT/profileboot/profiles/xenix/profile.txt"
head -c 10350592 /dev/zero > "$OUT/profileboot/disks/xenix.raw"
printf 'machine=lisa2\nharddisk=disks/xenix.raw\nfloppy=\nmonitor=amber\n' > "$OUT/profileboot/profiles/xenix/bmlisa.cfg"
python3 -c "import sys; sys.stdout.buffer.write(bytes(range(64, 128)))" > "$OUT/profileboot/profiles/xenix/bmlisa.pram"
cp "$OUT/profileboot/profiles/xenix/bmlisa.pram" "$OUT/profileboot/pram.before"
printf 'name=Gone\n' > "$OUT/profileboot/profiles/gone/profile.txt"
printf 'machine=lisa2\nharddisk=disks/gone.raw\n' > "$OUT/profileboot/profiles/gone/bmlisa.cfg"
run profileboot 60 "" "600 shot rom.ppm\n$(job 610 'disks')$(job 630 'profiles')$(job 650 'switch gone')$(job 670 'create Copy')700 quit\n"
check_log profileboot "BMLisa: profile SCO Xenix" "starts the profile in active.txt"
check_log profileboot "parameter memory from \./profiles/xenix/bmlisa\.pram" "with its own parameter memory"
check_log profileboot "hard disk \./disks/xenix\.raw" "and its hard disk"
has_colour profileboot rom 255 178 0 "and its amber screen"
check_log profileboot "job result: 200 3 new profiles" "makes one for each other hard disk"
check_log profileboot '"id":"workshop-3-0","name":"Workshop 3.0"' "named after its image"
check_log profileboot '"id":"twin-raw","name":"twin\.raw"' "two images with one name get their file types,"
check_log profileboot '"id":"twin-dc42","name":"twin\.dc42"' "both of them"
no_log profileboot '"name":"other"' "but not for a file that isn't a hard disk"
check_log profileboot "job result: 409 Its hard disk, gone\.raw, isn't there" "refuses one whose hard disk has gone"
if cmp -s "$OUT/profileboot/profiles/copy/bmlisa.pram" "$OUT/profileboot/pram.before"; then
    pass "profileboot: a new profile has a copy of the parameter memory"
else
    fail profileboot "the new profile's parameter memory isn't a copy"
fi
printf 'profile=gone\n' > "$OUT/profileboot/profiles/active.txt"
run profileboot 60 "" "$(key $F12 200)$(printf '230 shot menu.ppm\\n')$(key $ESC 240)$(job 260 'media')300 quit\n"
check_log profileboot "no hard disk" "at boot, one whose hard disk has gone starts without"
no_log profileboot "stopped" "and the Lisa runs"
has_colour profileboot menu 255 129 0 "the menu opens"
if [ ! -e "$OUT/profileboot/disks/gone.raw" ]; then
    pass "profileboot: no blank hard disk made for it"
else
    fail profileboot "a blank gone.raw was made"
fi
printf 'profile=nowhere\n' > "$OUT/profileboot/profiles/active.txt"
run profileboot 60 "" "200 quit\n"
check_log profileboot "Profile nowhere can't be read: started Main" "a profile that isn't there: Main"
# Another model needs a reboot (202).
if [ -f "$ROMS/L175REVC.bin" ]; then
    card profilemodel
    mkdir -p "$OUT/profilemodel/profiles/one"
    printf 'name=One\n' > "$OUT/profilemodel/profiles/one/profile.txt"
    printf 'machine=lisa1\nharddisk=none\n' > "$OUT/profilemodel/profiles/one/bmlisa.cfg"
    run profilemodel 60 "" "$(job 200 'switch one')400 quit\n"
    check_log profilemodel "job result: 202" "another model asks for a reboot"
    check_log profilemodel "Rebooting" "and gets it"
    run profilemodel 60 "" "$(job 200 'media')300 quit\n"
    check_log profilemodel "Lisa 1, ROMs" "and starts as it"
    check_log profilemodel '"id":"f1","name":"Lower Floppy"' "with two floppy drives"
fi

# The network menu's clock: F12, Network (nine down), Sync Time Now.
card clock
BMLISA_IP=192.0.2.1 run clock 60 "network=ethernet" "$(key $F12 100)$(downs 9 120)$(key $ENTER 170)190 shot before.ppm\n$(downs 8 200)$(key $ENTER 250)265 shot syncing.ppm\n400 shot after.ppm\n410 quit\n"
check_log clock "clock sync asked for" "Sync Time Now asks for the time"
differ clock syncing after

# What the Lisa writes to a floppy is on the card before it is ejected.
# (The boot ROM only reads, so test_floppy.cpp writes; the simulator's image
# is just compared after a reboot.)
card floppysafe
floppy "$OUT/floppysafe/write.dc42" 9
if "$HERE/build/test_floppy" "$OUT/floppysafe/write.dc42" > "$OUT/floppysafe/write.txt"; then
    pass "floppysafe: written straight to the image"
else
    fail floppysafe "$(cat "$OUT/floppysafe/write.txt")"
fi
floppy "$OUT/floppysafe/disks/a.dc42" 5
cp "$OUT/floppysafe/disks/a.dc42" "$OUT/floppysafe/a.before"
run floppysafe 60 "floppy=disks/a.dc42" "300 webui reboot\n400 quit\n"
check_log floppysafe "Rebooting" "reboots with a floppy in"
if python3 - "$OUT/floppysafe/disks/a.dc42" "$OUT/floppysafe/a.before" <<'EOF'
import sys
a, b = (open(p, 'rb').read() for p in sys.argv[1:])
assert a[:72] == b[:72] and a[84:] == b[84:] and a[72:80] != b[72:80]
EOF
then
    pass "floppysafe: the floppy is whole, its checksums written"
else
    fail floppysafe "the floppy's image isn't right after a reboot"
fi

# The updater (tools/update/test/run_tests.py tests more of it): a card with
# version 0.0.1's files, one of them changed, and a zip with 99.0.0's.
if [ "$(python3 "$ROOT/tools/update/updater_cfg.py" kernel)" = yes ]; then
    card update
    mkdir -p "$OUT/update-new/disks" "$OUT/update-old"
    echo "old kernel" > "$OUT/update/kernel_2712.img"
    echo "old readme" > "$OUT/update/README.txt"
    echo "disable_overscan=1" > "$OUT/update/config.txt"
    : > "$OUT/update-history.txt"
    gen() { python3 "$ROOT/tools/update/gen_update_manifest.py" "$@" --history "$OUT/update-history.txt" > /dev/null; }
    cp "$OUT/update"/*.img "$OUT/update"/*.txt "$OUT/update-old/"
    gen release --stage "$OUT/update-old" --version v0.0.1 --update-history
    echo "gpu_mem=64" >> "$OUT/update/config.txt"
    echo "new kernel" > "$OUT/update-new/kernel_2712.img"
    echo "new readme" > "$OUT/update-new/README.txt"
    echo "disable_overscan=0" > "$OUT/update-new/config.txt"
    echo "disks go here" > "$OUT/update-new/disks/README.txt"
    gen package --stage "$OUT/update-new" --version v99.0.0 --out "$OUT/update/bmlisa-update.zip"
    # Not now (one up from the last row): the Lisa starts, nothing changes.
    run update 60 "" "100 shot list.ppm\n110 job insert f0 | disks/a.dc42\n150 job-result\n152 job media\n156 job-result\n$(key $PGDN 160)170 shot end.ppm\n$(key $UP 175)$(key $ENTER 185)500 quit\n"
    check_log update "update: /bmlisa-update\.zip found" "a waiting update is found"
    check_log update "job result: 409" "no disks from the web UI on its screen"
    check_log update "job result: 200" "but the list of drives"
    check_log update "Lisa 2, ROMs" "Not Now starts the Lisa"
    if [ -e "$OUT/update/bmlisa-update.zip" ]; then
        pass "update: the zip stays for next time"
    else
        fail update "the zip has gone after Not Now"
    fi
    check_file update kernel_2712.img "^old kernel" "Not Now changes nothing"
    # Update now (another one up), and yes.
    run update 60 "" "$(key $PGDN 100)$(key $UP 110)$(key $UP 120)$(key $ENTER 130)150 shot sure.ppm\n$(key $ENTER 160)300 shot done.ppm\n$(key $ENTER 310)700 quit\n"
    check_log update "[Rr]eboot" "then it reboots"
    check_file update kernel_2712.img "^new kernel" "the new kernel"
    check_file update README.txt "^new readme" "and files"
    check_file update disks/README.txt "disks go here" "and a new one"
    check_file update config.txt "^gpu_mem=64" "a changed file is kept"
    check_file update backup/kernel/vdev/kernel_2712.img "^old kernel" "the old kernel is backed up"
    if [ -e "$OUT/update/bmlisa-update.zip" ] || [ -e "$OUT/update/update_tmp" ]; then
        fail update "the zip or update_tmp is still there"
    else
        pass "update: the zip and its working files are gone"
    fi
fi

# ---- The Lisa Office System ---------------------------------------------------

if [ -n "$LOS" ]; then
    card los "$LOS"
    # Boot to the desktop; the mouse opens the Desk menu; the Lisa's
    # power button (F10) shuts it down and it switches itself off; a key
    # switches it on again.
    script="1200 shot boot.ppm\n4500 shot desk.ppm\n"
    for i in 0 1 2 3 4 5 6 7 8 9; do
        script="$script$((4510 + i * 2)) mouse 4 1 0\n"
    done
    script="${script}4570 mouse 0 0 1\n4620 shot menu.ppm\n4630 mouse 0 0 0\n4700 shot closed.ppm\n"
    script="${script}4800 key 67 1\n4805 key 67 0\n7000 shot off.ppm\n7010 key 4 1\n7015 key 4 0\n7300 shot on.ppm\n7310 quit\n"
    run los 60 "" "$script"
    differ los boot desk
    differ los desk menu
    differ los menu closed
    check_log los "the Lisa switched itself off" "shuts down with the power button"
    has_colour los off 0 0 0 "dark once off"
    differ los off on
    no_log los "processor stopped" "the processor never stops"
else
    skip "los" "set BMLISA_LOS to a hard disk image with the Lisa Office System"
fi

# The Lisa Office System from a LisaEm hard disk (the same disk, made
# LisaEm's): it boots and shuts down, and Disk Copy's checksums are right
# after its writes.
if [ -n "$LOS" ]; then
    card los_dc42
    case "$LOS" in
    *.zip) unzip -p "$LOS" '*profile.raw' > "$OUT/los_dc42/los.raw" ;;
    *) cp "$LOS" "$OUT/los_dc42/los.raw" ;;
    esac
    python3 "$HERE/dc42.py" "$OUT/los_dc42/los.raw" "$OUT/los_dc42/disks/profile.dc42"
    rm "$OUT/los_dc42/los.raw"
    run los_dc42 60 "" "4500 shot desk.ppm\n4510 key 67 1\n4515 key 67 0\n7000 shot off.ppm\n7010 quit\n"
    differ los_dc42 desk off
    check_log los_dc42 "the Lisa switched itself off" "boots and shuts down from a LisaEm disk"
    if python3 "$HERE/dc42.py" --check "$OUT/los_dc42/disks/profile.dc42"; then
        pass "los_dc42: Disk Copy's checksums are right"
    else
        fail "los_dc42" "Disk Copy's checksums are wrong"
    fi
else
    skip "los_dc42" "set BMLISA_LOS to a hard disk image with the Lisa Office System"
fi

# Another hard disk while the Lisa runs (the web UI): the Lisa starts again
# from it, on a ProFile switched off and on (the boot ROM gave its error 52,
# or the processor halted); then a plain restart.
if [ -n "$LOS" ]; then
    card switch "$LOS"
    head -c 10350592 /dev/zero > "$OUT/switch/disks/blank.raw"
    run switch 60 "" "4500 shot desk.ppm\n4510 run ./disks/blank.raw\n5400 shot blank.ppm\n5410 webui coldstart\n6300 shot again.ppm\n6310 quit\n"
    check_log switch "hard disk \\./disks/blank\\.raw" "takes another hard disk while running"
    no_log switch "stopped" "the processor never stops"
    differ switch desk blank
    has_colour switch again 255 255 255 "the boot ROM runs after a restart"
else
    skip "switch" "set BMLISA_LOS to a hard disk image with the Lisa Office System"
fi

if [ -n "$LOS" ] && [ -n "$FLOPPY" ]; then
    card floppy "$LOS"
    cp "$FLOPPY" "$OUT/floppy/disks/floppy.image"
    run floppy 60 "" "4500 shot before.ppm\n4510 run ./disks/floppy.image\n4900 shot after.ppm\n4910 quit\n"
    check_log floppy "floppy ./disks/floppy.image in drive 1" "inserts the floppy (web UI)"
    differ floppy before after
else
    skip "floppy" "set BMLISA_LOS and BMLISA_FLOPPY to test a floppy"
fi

# ---- MacWorks XL: the Macintosh's Finder ---------------------------------------

if [ -n "$MACWORKS" ]; then
    card macworks "$MACWORKS"
    # To the File menu, hold the button, down to Open (the hard disk is
    # selected), let go: the hard disk's window opens.
    run macworks 60 "" "3600 shot finder.ppm\n3700 mouse 10 2 0\n3702 mouse 10 2 0\n3704 mouse 10 2 0\n3706 mouse 10 2 0\n3708 mouse 10 0 0\n3740 mouse 0 0 1\n3800 shot menu.ppm\n3801 mouse 0 10 1\n3803 mouse 0 10 1\n3805 mouse 0 10 1\n3807 mouse 0 6 1\n3840 mouse 0 0 0\n4400 shot window.ppm\n4410 quit\n"
    differ macworks finder menu
    differ macworks finder window
    no_log macworks "processor stopped" "the processor never stops"
else
    skip "macworks" "set BMLISA_MACWORKS to a hard disk image with MacWorks XL"
fi

# ---- Xenix: from its boot floppy -------------------------------------------------

if [ -n "$XENIX" ] && [ -n "$XENIX_BOOT" ]; then
    card xenix "$XENIX"
    cp "$XENIX_BOOT" "$OUT/xenix/disks/boot.dc42"
    # An installed Xenix hard disk isn't started by the boot ROM (error 75):
    # Apple+3 (Startup From...), Apple+2 (the floppy), and at Xenix's boot
    # loader, pf(0,0)xenix (it misses the first key typed: an x, deleted).
    boot='3600 key 224 1\n3604 key 32 1\n3608 key 32 0\n3612 key 224 0\n3700 key 224 1\n3704 key 31 1\n3708 key 31 0\n3712 key 224 0\n5400 type x\n5420 type x\n5440 key 42 1\n5444 key 42 0\n5460 type pf(0,0)xenix\n5570 key 40 1\n5574 key 40 0\n'
    # The image wasn't shut down: y cleans its file system, and Xenix shuts
    # down.
    run xenix 60 "harddisk=disks/profile.raw floppy=disks/boot.dc42" "${boot}10800 shot clean.ppm\n10800 type y\n10810 key 40 1\n10814 key 40 0\n18000 quit\n"
    cp "$OUT/xenix/log.txt" "$OUT/xenix/log1.txt"
    # Then it starts: Apple+d is Control-d (normal startup), Return keeps
    # the time, root logs in, Return keeps the terminal, ls.
    run xenix 60 "harddisk=disks/profile.raw floppy=disks/boot.dc42" "${boot}10800 shot single.ppm\n10800 key 224 1\n10804 key 7 1\n10808 key 7 0\n10812 key 224 0\n13000 key 40 1\n13004 key 40 0\n16000 shot login.ppm\n16010 type root\n16100 key 40 1\n16104 key 40 0\n17500 key 40 1\n17504 key 40 0\n18000 shot shell.ppm\n18010 type ls /\n18100 key 40 1\n18104 key 40 0\n19000 shot ls.ppm\n19010 quit\n"
    differ xenix clean single
    differ xenix single login
    differ xenix login shell
    differ xenix shell ls
    no_log xenix "processor stopped" "the processor never stops"
else
    skip "xenix" "set BMLISA_XENIX and BMLISA_XENIX_BOOT (its boot floppy) to test Xenix"
fi

# ---- The Workshop: typing ------------------------------------------------------

if [ -n "$WORKSHOP" ]; then
    card workshop "$WORKSHOP"
    # F (File Manager), L (List), Return.
    run workshop 60 "" "5400 shot prompt.ppm\n5402 key 9 1\n5406 key 9 0\n5500 shot filemgr.ppm\n5510 key 15 1\n5514 key 15 0\n5600 key 40 1\n5604 key 40 0\n5800 shot list.ppm\n5810 quit\n"
    differ workshop prompt filemgr
    differ workshop filemgr list
else
    skip "workshop" "set BMLISA_WORKSHOP to a hard disk image with the Workshop"
fi

echo
echo "$FAILED failed, $SKIPPED skipped"
[ $FAILED -eq 0 ]
