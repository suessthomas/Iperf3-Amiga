# iperf3 for AmigaOS 68k. Run inside the amiga-compiler image:  make -j8
CC     = m68k-amigaos-gcc
DATE  ?= 22.12.2026
SRC    = cjson dscp iperf_api iperf_client_api iperf_error iperf_locale \
         iperf_server_api iperf_tcp iperf_time iperf_udp iperf_util \
         main net tcp_info timer units
CPUS   = 000 020 060
F000   = -m68000
F020   = -m68020 -msoft-float
F060   = -m68060 -msoft-float
CFLAGS = -std=gnu17 -O2 -fomit-frame-pointer -Wall -I. -I../src -include amiga_compat.h

all: $(CPUS:%=out/iperf3.%)

define RULES
out/$(1)/%.o: ../src/%.c $(wildcard ../src/*.h) amiga_compat.h iperf_config.h version.h Makefile
	@mkdir -p out/$(1)
	$$(CC) $$(F$(1)) $$(CFLAGS) $$(if $$(filter main,$$*),-Dmain=iperf_main) -c $$< -o $$@
out/$(1)/amiga_net.o: amiga_net.c amiga_compat.h Makefile
	@mkdir -p out/$(1)
	$$(CC) $$(F$(1)) -O2 -Wall -I. -DAMIGA_DATE='"$(DATE)"' -DAMIGA_CPU='"68$(1)"' -c $$< -o $$@
out/iperf3.$(1): $(SRC:%=out/$(1)/%.o) out/$(1)/amiga_net.o
	$$(CC) $$(F$(1)) -s -o $$@ $$^ -lm
endef
$(foreach c,$(CPUS),$(eval $(call RULES,$(c))))

clean:
	rm -rf out
.PHONY: all clean
