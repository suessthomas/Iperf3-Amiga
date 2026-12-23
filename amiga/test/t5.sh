#!/bin/bash
# option handling and UDP receiving on a 68030, an older build (iperf3.a3) against the new one
cd "$(dirname "$0")"; H=../host/src/iperf3; G=emu/mt/r16; rm -f $G/hdone* $G/go*
w(){ for i in $(seq 1 300); do [ -f $G/$1 ] && return; sleep 0.2; done; }
h(){ p=$1; shift; echo "$p [$*]: $(timeout 7 $H -c 127.0.0.1 -p $p "$@" 2>&1 | grep -E 'receiver|error' | tail -1 | tr -s ' ')"; sleep 0.8; }
$H -s -p 5201 >srv16.log 2>&1 & S=$!
( w go1; sleep 2
  for p in 5203 5202 5203; do h $p -u -b 1M -l 1400 -P 3 -t 1; done
  h 5203 -t 1 -P 15 --bidir; h 5203 -t 1 -P 16 --bidir; h 5203 -t 1 -P 30; h 5203 -t 1; h 5203 -u -b 1M -l 1400 -P 3 -t 1 --bidir
  echo x >$G/hdone ) >host16.log 2>&1 & C=$!
CPU=68030 ./run.sh "Run >NIL: iperf3.a3 -s -p 5202 >r16/sold
Run >NIL: iperf3.020 -s -p 5203 >r16/snew
Echo x >r16/go1
Lab l1
Wait 1
If NOT EXISTS r16/hdone
Skip l1 BACK
EndIf
iperf3.020 -c 127.0.0.1 -p 5201 -P 16 --bidir >r16/p31
iperf3.020 -c 127.0.0.1 -p 5201 -u -R -b 20M -l 1400 -t 2 >r16/udpr
iperf3.020 -c 127.0.0.1 -p 5201 -u -R -b 2M -l 1400 -n 100K >r16/udpn" 90
kill $S $C 2>/dev/null; cat host16.log; for f in p31 udpr udpn; do echo "$f: $(grep -E 'receiver|error' $G/$f | tail -1)"; done; grep error $G/snew
