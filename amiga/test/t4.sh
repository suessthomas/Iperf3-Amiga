#!/bin/bash
# delayed connections, Amiga as server only, one server run per client run
cd "$(dirname "$0")"; H=../host/src/iperf3
python3 delay.py 5212 5202 2>/dev/null & Q=$!
( n=0; for t in "-t 1 -R" "-t 1" "-t 1 -R" "-t 1 -R" "-t 1 --bidir" "-u -b 2M -t 1 -R"; do n=$((n+1))
  for i in $(seq 1 200); do [ -f emu/mt/r10/go$n ] && ss -ltn | grep -q ':5202 ' && break; sleep 0.2; done
  sleep 0.7; [ "${t#-u}" = "$t" ] && p=5212 || p=5202
  echo "## $n: $t"; timeout 12 $H -c 127.0.0.1 -p $p $t | grep -E 'sender|receiver|error'; done ) >hostclient10.log 2>&1 & C=$!
S=""; for n in 1 2 3 4 5 6; do rm -f emu/mt/r10/go$n; S="$S
Echo x >r10/go$n
iperf3.060 -s -1 -p 5202 >r10/s$n
Wait 2"; done
./run.sh "$S" 75
kill $Q $C 2>/dev/null; cat hostclient10.log
