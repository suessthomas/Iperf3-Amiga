# iperf3 for AmigaOS (68k)

Unofficial port of [iperf3](https://github.com/esnet/iperf) to classic AmigaOS.
It measures the TCP and UDP throughput between an Amiga and any other computer
running iperf3, in both directions.

**Status: beta.** All functions below were tested in FS-UAE against iperf3
3.22.2 on Linux. On real hardware, TCP and UDP work in both directions, tested
with 3.15-amiga4 against iperf3 3.22.2 on Windows 11 and Linux (WSL):

| Machine | TCP/IP stack | TCP to / from the Amiga | UDP from the Amiga |
|---|---|---|---|
| Amiga 2000, 68060, ZZ9000 (Zorro II) | Roadshow | 1100 / 190 KB/s | 235 KB/s |
| Amiga 500, 68030 | Roadshow | 800 / 310 KB/s | 575 KB/s |

Do not use 3.15-amiga1 and -amiga2: the first hangs, the second can take the
Amiga off the network when it sends UDP. Reports from other machines, network
cards and stacks are welcome, please open an issue.

## Download

Get the `.lha` from the [releases](../../releases) and copy the right file to
`C:` as `iperf3`:

| File | CPU |
|---|---|
| `iperf3.060` | 68060 |
| `iperf3.020` | 68020, 68030, 68040 |
| `iperf3.000` | 68000, 68010 |

Requirements: AmigaOS 2.04 or newer and a TCP/IP stack with
`bsdsocket.library` V4. No FPU and no `Stack` command needed.

## Usage

Easiest with the Amiga as server:

```
Amiga:  iperf3 -s                 (Ctrl-C ends it)
PC:     iperf3 -c <amiga>         PC -> Amiga
        iperf3 -c <amiga> -R      Amiga -> PC
```

With the Amiga as client, while the PC runs `iperf3 -s`:

```
iperf3 -c <pc>                    Amiga -> PC
iperf3 -c <pc> -R                 PC -> Amiga
iperf3 -c <pc> -w 64K             with 64 KB socket buffers
iperf3 -c <pc> -l 4K              with 4 KB per send/receive call
iperf3 -c <pc> -u -b 5M           UDP at 5 Mbit/s, shows losses
```

On the Amiga 500 with 68030, `-l 4K` sends TCP about 20 % faster than the
default of 128 KB; larger socket buffers (`-w 128K`) make it slower.

`iperf3 --help` lists all options.

## Differences to other systems

- Based on iperf 3.15, the last version without threads: a `bsdsocket.library`
  descriptor belongs to one task. It talks to newer versions.
- IPv4 only, no authentication, no `-D` (use `Run`), no CPU load (always 0 %),
  no retransmit counter when the Amiga sends. `--pacing-timer` below 10 ms
  counts as 10 ms.
- At most 30 parallel streams, 15 with `--bidir`. `-Z` and `-A` from the client
  are ignored.
- The JSON type checks (CVE-2024-53580) and the limits for parameters from the
  client (CVE-2026-148288) of later versions are included. Still, do not leave
  the server reachable from the internet.
- iperf3 sends its UDP hello in host byte order. This port uses the order of
  PCs, so UDP does not work with other big endian systems; TCP does.

## Building

The compiler is the Docker image `sacredbanana/amiga-compiler:m68k-amigaos`:

```
docker run --rm -v "$PWD":/w -w /w/amiga sacredbanana/amiga-compiler:m68k-amigaos make -j8
```

The programs end up in `amiga/out/`. The Amiga layer is in `amiga/`
(`amiga_net.c`, `amiga_compat.h`); the changes to the iperf3 sources are small
and marked with `__amigaos__`. `amiga/test/` holds the FS-UAE test scripts as
used by the author; their paths need adapting.

## License

iperf3 is Copyright (c) 2014-2023 The Regents of the University of California,
through Lawrence Berkeley National Laboratory, and comes under a BSD style
license, see [LICENSE](LICENSE). The port is under the same license. It is not
affiliated with or endorsed by ESnet or Berkeley Lab. The original readme is in
[README.upstream.md](README.upstream.md).
