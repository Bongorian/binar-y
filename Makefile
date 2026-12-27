.DELETE_ON_ERROR:
LOCAL := $(CURDIR)/.cache/toolchain/usr/bin/arm-none-eabi-
CROSS_COMPILE ?= $(if $(wildcard $(LOCAL)gcc),$(LOCAL),arm-none-eabi-)
ARM := $(CROSS_COMPILE)gcc
WARN := -Wall -Wextra -Werror
SRC := src/eco.c src/power.c src/touch.c src/probe.c src/perf.c src/start.S src/runtime.c src/sd.c src/storage.c src/main.c src/usb_midi.c src/midi.c src/ui.c src/machine.c src/synth.c src/audio.c src/dma.c
FLAGS := -mcpu=arm926ej-s -marm -ffunction-sections -mfloat-abi=soft -Os -g -ffreestanding -fno-builtin -nostdlib $(WARN)
.PHONY: all check emulate clean
all: build/TRACE.BIN build/brain.zImage build/BINAR-Y.BIN build/PERF.BIN
build/TRACE.BIN: tools/trace.py | build
	python3 -c "from tools.trace import create; from pathlib import Path; Path('$@').write_bytes(create())"
build/PERF.BIN: tests/blank_perf.py | build
	python3 $<
build/BINAR-Y.BIN: tests/blank.py | build
	python3 tests/blank.py
build:
	mkdir -p build
build/brain.elf: src/live_keys.h src/pad_ui.inc $(SRC) src/link.ld src/perf.h src/midi.h src/storage.h src/ui.h src/type.inc src/board.h src/machine.h src/dma.h Makefile | build
	$(ARM) $(FLAGS) -T src/link.ld -Wl,-Map=build/brain.map -o $@ $(SRC) -lgcc
	$(CROSS_COMPILE)size $@
build/brain.zImage: build/brain.elf
	$(CROSS_COMPILE)objcopy -O binary $< $@
	python3 tests/header.py $@
build/rhythm: src/midi.c src/midi.h src/machine.c src/synth.c tests/rhythm.c src/machine.h | build
	$(CC) -Isrc -std=c11 $(WARN) -O2 src/midi.c src/machine.c src/synth.c tests/rhythm.c -o $@
build/unit: src/live_keys.h src/midi.c src/midi.h src/machine.c src/synth.c tests/unit.c src/machine.h | build
	$(CC) -Isrc -std=c11 $(WARN) -O2 src/midi.c src/machine.c src/synth.c tests/unit.c -o $@
DTDIR ?= .cache/brainux-audio/testing/common-test3/boot
build/soak: src/perf.c src/perf.h tests/soak.c src/dma.c src/dma.h src/machine.h src/machine.c src/midi.c src/midi.h src/synth.c src/board.h | build
	$(CC) -Isrc -std=c11 $(WARN) -O2 src/machine.c src/midi.c src/synth.c src/perf.c tests/soak.c -o $@
.PHONY: midi
midi: build/binar-y-midi
build/binar-y-midi: src/perf.h tools/export.c src/machine.c src/midi.c src/storage.c src/synth.c src/machine.h src/storage.h src/midi.h | build
	$(CC) -Isrc -std=c11 $(WARN) -O2 tools/export.c src/storage.c src/machine.c src/midi.c src/synth.c -o $@
build/mod_probe: tests/mod_probe.c src/machine.c src/midi.c src/synth.c src/machine.h src/midi.h | build
	$(CC) -Isrc -std=c11 $(WARN) -O2 src/machine.c src/midi.c src/synth.c tests/mod_probe.c -o $@
build/soundcheck/fold-mod.wav: build/mod_probe
	mkdir -p build/soundcheck
	build/mod_probe > $@
check: all build/instrument build/perf build/rhythm build/soundcheck/fold-mod.wav build/unit build/soak build/ui build/storage midi
	build/instrument
	build/perf
	python3 tests/perf_report.py
	python3 tests/export.py
	build/storage
	build/rhythm
	build/ui
	python3 tests/screen.py
	build/soak
	build/unit $(wildcard $(DTDIR)/imx28-pwsh[45].dtb)
	python3 tests/header.py build/brain.zImage
emulate: check
	python3 tests/fetch_dtbs.py
	PYTHONPATH=.cache/py python3 tests/emulate.py $(DTDIR)
	PYTHONPATH=.cache/py python3 tests/boot_signal.py $(DTDIR)
	PYTHONPATH=.cache/py python3 tests/codec.py $(CROSS_COMPILE)nm
	PYTHONPATH=.cache/py python3 tests/charge.py $(CROSS_COMPILE)nm
	PYTHONPATH=.cache/py python3 tests/eco.py $(CROSS_COMPILE)nm
	python3 tests/power_report.py
	PYTHONPATH=.cache/py python3 tests/usb.py $(CROSS_COMPILE)nm
	PYTHONPATH=.cache/py:tools python3 tests/probe.py $(CROSS_COMPILE)nm
clean:
	rm -f build/TRACE.BIN build/demo $(foreach name,SET PRESS RIVET BREACH SPLIT,$(addprefix build/demos/$(name).,BIN raw wav))
	rm -f build/instrument build/alter.png build/touch.png build/ghost.png build/dual.png build/bit-live.png build/keytest.png build/unit-one.png build/alter.rgb565 build/touch.rgb565 build/ghost.rgb565 build/dual.rgb565 build/bit-live.rgb565 build/keytest.rgb565 build/unit-one.rgb565 build/perf build/perf-demo.html build/perf-demo.csv build/perf-demo-cases.csv build/perf-demo-voices.csv build/perf-sim.bin build/clock-sim.bin build/PERF.BIN build/perf.png build/perf.rgb565 build/rhythm build/mod_probe build/soundcheck/fold-mod.wav build/binar-y-midi build/poly.rgb565 build/poly.png build/trig.rgb565 build/trig.png build/mod.rgb565 build/mod.png build/groove.rgb565 build/groove.png build/motion.rgb565 build/motion.png build/route.png build/route.rgb565 build/brain.elf build/brain.map build/brain.zImage build/unit build/soak build/ui build/storage build/boot.png build/screen.png build/scene.png build/scene.rgb565 build/chain.png build/chain.rgb565 build/chain-live.png build/chain-live.rgb565 build/picker.png build/picker.rgb565 build/boot.rgb565 build/screen.rgb565 build/song.png build/empty.png build/end.png build/song.rgb565 build/empty.rgb565 build/end.rgb565 build/ready.rgb565 build/edit.rgb565 build/order.rgb565 build/outro.rgb565 build/ready.png build/edit.png build/order.png build/outro.png build/voice.png build/tones.png build/tones.rgb565 build/pcm.rgb565 build/pcm.png build/bits.png build/voice.rgb565 build/bits.rgb565
build/ui: src/perf.c src/perf.h src/midi.h src/ui.c src/ui.h src/type.inc src/board.h src/machine.h src/machine.c src/midi.c src/synth.c tests/ui.c | build
	$(CC) -Isrc -DUI_TEST -std=c11 $(WARN) -O2 src/ui.c src/machine.c src/midi.c src/synth.c src/perf.c tests/ui.c -o $@
build/storage: src/perf.h src/storage.c src/storage.h src/machine.h src/machine.c src/midi.c src/midi.h src/synth.c tests/storage.c | build
	$(CC) -Isrc -std=c11 $(WARN) -O2 src/machine.c src/midi.c src/synth.c tests/storage.c -o $@
.PHONY: check-fat
check-fat: all
	PATH="$(CURDIR)/.cache/mtools/usr/bin:$$PATH:/usr/sbin" python3 tests/fat.py

.PHONY: sd
build/demo: tools/demo.c src/storage.c src/storage.h src/machine.h src/instrument.inc src/machine.c src/midi.c src/midi.h src/synth.c src/perf.h | build
	$(CC) -Isrc -std=c11 $(WARN) -O2 tools/demo.c src/machine.c src/midi.c src/synth.c -o $@
.PHONY: demos
demos: build/demo
	mkdir -p build/demos
	build/demo
	python3 tools/demo_audio.py
sd: all demos ce-power
	sha256sum -c vendor/boot.sha256
	PATH="$(CURDIR)/.cache/mtools/usr/bin:$$PATH:/usr/sbin" python3 tools/sd_image.py
	PATH="$(CURDIR)/.cache/mtools/usr/bin:$$PATH:/usr/sbin" python3 tools/sd_image.py --demo

.PHONY: release
release: emulate check-fat check-ce sd
	PYTHONPATH=.cache/py:tools python3 tests/auto_diag.py $(DTDIR)
	python3 tools/release.py

build/perf: src/perf.h src/perf.c src/machine.h src/machine.c src/midi.c src/midi.h src/synth.c src/storage.c src/storage.h tests/perf.c | build
	$(CC) -Isrc -std=c11 $(WARN) -O2 src/machine.c src/midi.c src/synth.c src/storage.c src/perf.c tests/perf.c -o $@

build/brain.elf build/ui build/mod_probe build/perf build/binar-y-midi build/storage build/soak build/unit build/rhythm: src/instrument.inc
build/ui: src/pad_ui.inc
build/instrument: tests/instrument.c src/machine.h src/instrument.inc src/machine.c src/midi.c src/midi.h src/synth.c src/touch.c src/board.h | build
	$(CC) -Isrc -std=c11 $(WARN) -O2 src/machine.c src/midi.c src/synth.c tests/instrument.c -o $@

build/column.zImage: $(SRC) $(wildcard src/*.h src/*.inc) src/link.ld Makefile | build
	$(ARM) $(FLAGS) -DCOLUMN_BENCH -T src/link.ld -o build/column.elf $(SRC) -lgcc
	$(CROSS_COMPILE)objcopy -O binary build/column.elf $@
	python3 tests/header.py $@

.PHONY: trial
trial: build/trial.zImage
build/trial.elf: $(SRC) $(wildcard src/*.h src/*.inc) src/link.ld Makefile | build
	$(ARM) $(FLAGS) -DRAM_TRIAL -T src/link.ld -Wl,-Map=build/trial.map -o $@ $(SRC) -lgcc
build/trial.zImage: build/trial.elf
	$(CROSS_COMPILE)objcopy -O binary $< $@
	python3 tests/header.py $@

.PHONY: check-trial dev-sd
check-trial: trial
	PYTHONPATH=.cache/py:tools python3 tests/probe.py $(CROSS_COMPILE)nm --trial
	PYTHONPATH=tools python3 tests/link.py
dev-sd: demos trial all ce-power check-trace
	sha256sum -c vendor/boot.sha256
	PATH="$(CURDIR)/.cache/mtools/usr/bin:$$PATH:/usr/sbin" python3 tools/sd_image.py --dev
build/demo build/instrument build/ui build/unit build/mod_probe build/perf build/binar-y-midi build/storage build/soak build/rhythm: src/sampler.inc
build/ui: src/sample_ui.inc

.PHONY: ce-power
ce-power: vendor/boot.zip | build
	sha256sum -c vendor/boot.sha256
	python3 tools/ce_build.py $(CROSS_COMPILE)

.PHONY: check-ce
check-ce: ce-power
	PYTHONPATH=.cache/py python3 tests/ce_bench.py
	python3 tests/ce_report.py

.PHONY: ce-trace
ce-trace: vendor/boot.zip | build
	sha256sum -c vendor/boot.sha256
	python3 tools/ce_trace_build.py $(CROSS_COMPILE)

.PHONY: check-trace
check-trace: ce-trace trial
	PYTHONPATH=.cache/py python3 tests/ce_trace.py
	PYTHONPATH=.cache/py python3 tests/ntc.py $(CROSS_COMPILE)nm

build/brain.elf build/trial.elf build/unit build/storage build/demo build/ui build/soak build/rhythm build/perf build/mod_probe build/instrument build/binar-y-midi: src/library.inc
build/brain.elf build/trial.elf build/storage build/demo build/binar-y-midi build/perf: src/library_sd.inc
build/brain.elf build/trial.elf build/ui: src/library_ui.inc

build/library-test: tests/library.c src/storage.c src/library_sd.inc src/library.inc src/machine.c src/synth.c src/midi.c src/machine.h src/storage.h src/sampler.inc src/instrument.inc | build
	$(CC) -Isrc -std=c11 $(WARN) -O2 tests/library.c src/machine.c src/midi.c src/synth.c -o $@
sd dev-sd: build/library-test

build/brain.elf build/trial.elf build/unit build/storage build/demo build/ui build/soak build/rhythm build/perf build/mod_probe build/instrument build/binar-y-midi build/library-test: src/workflow.inc
build/brain.elf build/trial.elf build/ui: src/flow_ui.inc
build/workflow: tests/workflow.c src/machine.c src/machine.h src/synth.c src/midi.c src/instrument.inc src/sampler.inc src/library.inc src/workflow.inc | build
	$(CC) -Isrc -std=c11 $(WARN) -O2 src/machine.c src/midi.c src/synth.c tests/workflow.c -o $@
.PHONY: check-workflow
check-workflow: build/workflow
	build/workflow
check: check-workflow

vendor/boot.zip: tools/prepare_boot.sh tools/quiet_boot.sh tools/boot_bundle.py docs/boot-sources.md
	CROSS_COMPILE="$(CROSS_COMPILE)" bash tools/prepare_boot.sh
