#!/bin/bash
# senders with a fixed rate and UDP without limit on a 68030; results in emu/mt/r9
cd "$(dirname "$0")"; H=../host/src/iperf3
$H -s -p 5201 >srv9.log 2>&1 & S=$!
( for t in "-u -R -b 0 -l 1400 -t 2" "-R -b 1M -l 8K -t 2" "-u -R -b 3M -l 1400 -t 2"; do for i in $(seq 1 100); do ss -ltn | grep -q ':5202 ' && break; sleep 0.3; done
  sleep 1; echo "## host client $t"; timeout 12 $H -c 127.0.0.1 -p 5202 $t | grep -E 'receiver|error'; done ) >hostclient9.log 2>&1 & C=$!
A="-c 127.0.0.1 -p 5201"
CPU=68030 ./run.sh "iperf3.020 $A -b 1M -l 8K -t 2 >r9/tcp1M
iperf3.020 $A -u -b 3M -l 1400 -t 2 >r9/udp3M
iperf3.000 $A -t 1 >r9/tcp000
iperf3.000 $A -u -b 1M -l 1400 -t 2 >r9/udp000
iperf3.020 -s -1 -p 5202 >r9/s1
Wait 1
iperf3.020 -s -1 -p 5202 >r9/s2
Wait 1
iperf3.000 -s -1 -p 5202 >r9/s3" 75
kill $S $C 2>/dev/null
for f in tcp1M udp3M tcp000 udp000; do echo "== $f"; grep -E 'receiver|error' emu/mt/r9/$f; done; cat hostclient9.log
