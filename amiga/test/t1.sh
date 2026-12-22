#!/bin/bash
# functional test: Amiga <-> native iperf3 3.22.2 over UAE's bsdsocket emulation
cd "$(dirname "$0")"; H=../host/src/iperf3; X=${X:-iperf3.060}
$H -s -p 5201 > srv.log 2>&1 & S=$!
# Amiga as server: host clients start once the port answers
( for t in "-t 2" "-t 2 -R" "-u -b 2M -t 2"; do
    for i in $(seq 1 240); do ss -ltn | grep -q ':5202 ' && break; sleep 0.5; done
    sleep 1; echo "## host client $t"; timeout 20 $H -c 127.0.0.1 -p 5202 $t; echo "rc $?"
  done ) > hostclient.log 2>&1 & C=$!
A="$X -c 127.0.0.1 -p 5201"
./run.sh "$X -v >r/ver
$A -t 1 >r/tcp
$A -t 2 -R >r/rev
$A -t 1 -P 3 >r/par
$A -t 1 --bidir >r/bidir
$A -t 1 -w 64K -V >r/win
$A -u -b 2M -t 2 >r/udp
$A -u -b 2M -t 2 -R >r/udpr
$A -n 1M -J >r/json
$A -n 1M -F MTest:iperf3.000 >r/file
$X -c 127.0.0.1 -p 5999 >r/refused
echo \"rc \$RC\" >>r/refused
$X -c no.such.host.invalid >r/nohost
$X -6 -c 127.0.0.1 >r/v6
Run >NIL: $A -t 30 >r/brk
Wait 4
Status COM=$X >ENV:p
Break \`Type ENV:p\` C
Wait 2
Status >r/status
$X -s -p 5202 -1 >r/s1
$X -s -p 5202 -1 >r/s2
$X -s -p 5202 -1 >r/s3
Avail >r/avail" 75
kill $S $C 2>/dev/null
for f in ver tcp rev par bidir win udp udpr file refused nohost v6 brk status s1 s2 s3; do echo "===== $f"; tail -${N:-14} emu/mt/r/$f; done
echo "===== json"; python3 -c "import json;d=json.load(open('emu/mt/r/json'));print(d['start']['version'],d['start']['system_info'],d['end']['sum_received'])"
echo "===== hostclient"; cat hostclient.log; echo ==== srv; grep -i error srv.log
