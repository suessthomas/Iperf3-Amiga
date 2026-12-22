#!/bin/bash
# delayed connections (0.4 s each way), Amiga as client and as server; results in emu/mt/r6
cd "$(dirname "$0")"; H=../host/src/iperf3
$H -s -p 5201 >srv6.log 2>&1 & S=$!; python3 delay.py 5211 5201 2>/dev/null & P=$!; python3 delay.py 5212 5202 2>/dev/null & Q=$!
( for t in "-t 2" "-t 2 -R" "-t 1 --bidir"; do for i in $(seq 1 120); do ss -ltn | grep -q ':5202 ' && break; sleep 0.5; done
  sleep 1; echo "## host client $t"; timeout 15 $H -c 127.0.0.1 -p 5212 $t | grep -E 'sender|receiver|error'; done ) >hostclient6.log 2>&1 & C=$!
A="iperf3.060 -c 127.0.0.1 -p 5211"
./run.sh "$A -t 1 >r6/fwd
Wait 2
$A -t 1 -R >r6/rev
Wait 2
$A -t 1 --bidir >r6/bidir
Wait 2
iperf3.060 -s -1 -p 5202 >r6/s1
Wait 1
iperf3.060 -s -1 -p 5202 >r6/s2
Wait 1
iperf3.060 -s -1 -p 5202 >r6/s3" 60
kill $S $P $Q $C 2>/dev/null
for f in fwd rev bidir s1 s2 s3; do echo "== $f"; grep -E 'sender|receiver|error' emu/mt/r6/$f; done; cat hostclient6.log
