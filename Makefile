ARCH ?= $(shell uname -m)
APP = AutoDrum.app/Contents
SWIFT = $(wildcard Sources/*.swift)
FLAGS = -arch $(ARCH) -Wall -Wextra -std=c++20 -O3 -ISources -mmacosx-version-min=14.0
OBJ = .build/Jam.o .build/Audio.o .build/Take.o .build/Amp.o $(NAM_OBJ)
FW = -framework CoreAudio -framework CoreFoundation -framework AudioToolbox -framework CoreMIDI

.PHONY: all run test devices
all: AutoDrum.app/Contents/_CodeSignature/CodeResources

include Tools/nam.mk

$(APP)/_CodeSignature/CodeResources: .build/AutoDrum Info.plist $(wildcard Resources/*)
	mkdir -p $(APP)/MacOS $(APP)/Resources
	cp Info.plist $(APP)/
	cp Resources/* .build/deps/NAM-Credits.txt $(APP)/Resources/
	cp .build/AutoDrum $(APP)/MacOS/
	codesign --force --sign - --identifier local.jacob.AutoDrum AutoDrum.app
	codesign --verify --strict AutoDrum.app

.build/AutoDrum: $(SWIFT) $(OBJ)
	mkdir -p .build/modules
	swiftc -O -module-cache-path .build/modules -target $(ARCH)-apple-macosx14.0 -import-objc-header Sources/Bridge.h $(SWIFT) $(OBJ) -lc++ $(FW) -framework AVKit -o $@

.build/%.o: Sources/%.cpp $(wildcard Sources/*.hpp) Sources/Bridge.h Makefile
	mkdir -p .build
	clang++ $(FLAGS) -c $< -o $@

run: all
	open AutoDrum.app

test: .build/Jam.o
	clang++ $(FLAGS) Tests/DSP.cpp .build/Jam.o -o .build/dsp
	.build/dsp

devices: $(OBJ)
	clang++ $(FLAGS) Tests/Devices.cpp $(OBJ) $(FW) -o .build/devices
	.build/devices

io: .build/Jam.o .build/Take.o
	clang++ $(FLAGS) Tests/IO.cpp .build/Jam.o .build/Take.o -o .build/io
	.build/io

.PHONY: check io riffs smart
riffs: .build/Jam.o
	clang++ $(FLAGS) Tests/Riffs.cpp .build/Jam.o -o .build/riffs
	.build/riffs

check: test io riffs mix pulse groove smart styles auto-style clip-tap routes amp-test

.PHONY: auto-style
auto-style: .build/Jam.o
	clang++ $(FLAGS) Tests/AutoStyle.cpp .build/Jam.o -o .build/auto-style
	.build/auto-style

.PHONY: styles
styles: .build/Jam.o
	clang++ $(FLAGS) Tests/Styles.cpp .build/Jam.o -o .build/styles-test
	.build/styles-test

.build/listen: Tests/Listen.cpp .build/Jam.o
	clang++ $(FLAGS) $^ -o $@

smart: .build/Jam.o
	clang++ $(FLAGS) Tests/Smart.cpp .build/Jam.o -o .build/smart-test
	.build/smart-test

.PHONY: groove
groove: .build/Jam.o
	clang++ $(FLAGS) Tests/Groove.cpp .build/Jam.o -o .build/groove
	.build/groove

.PHONY: pulse replay
pulse: .build/Jam.o
	clang++ $(FLAGS) Tests/Pulse.cpp .build/Jam.o -o .build/pulse
	.build/pulse

REPLAY_ARGS ?= -40 140 1 4 2 0 -1
replay: .build/Jam.o
	clang++ $(FLAGS) Tests/Replay.cpp .build/Jam.o -o .build/replay
	.build/replay "$(TAKE)" $(REPLAY_ARGS)

.PHONY: mix
mix: .build/Jam.o
	clang++ $(FLAGS) Tests/DrumMix.cpp .build/Jam.o -o .build/mix
	.build/mix

# Optional real-guitar tests. fetch-di downloads additional test fixtures.
DI_PYTHON ?= .build/di/env/bin/python
.PHONY: fetch-di check-di check-smart check-sections check-pulse check-styles
fetch-di:
	python3 Tools/fetch_di.py

.build/di/engine.dylib: Tests/DI.cpp .build/Jam.o .build/Amp.o $(NAM_OBJ)
	mkdir -p .build/di
	clang++ $(FLAGS) -dynamiclib $^ -o $@

check-di: .build/di/engine.dylib
	$(DI_PYTHON) Tools/check_di.py $(DI_ARGS)

check-smart: .build/di/engine.dylib
	$(DI_PYTHON) Tools/check_smart.py $(DI_ARGS)

check-sections: .build/di/engine.dylib
	$(DI_PYTHON) Tools/check_sections.py $(DI_ARGS)

check-styles: .build/di/engine.dylib
	$(DI_PYTHON) Tools/check_styles.py $(DI_ARGS)

check-pulse: .build/di/engine.dylib
	$(DI_PYTHON) Tools/check_pulse.py $(DI_ARGS)

.PHONY: check-low clip-tap
check-low: .build/di/engine.dylib
	$(DI_PYTHON) Tools/check_low.py $(DI_ARGS)

clip-tap: .build/Jam.o
	clang++ $(FLAGS) Tests/ClipTap.cpp .build/Jam.o -o .build/clip-tap
	.build/clip-tap

CLIP_SOURCES = Sources/ClipAudio.swift Sources/ClipCanvas.swift Sources/ClipWriter.swift Sources/KitGeometry.swift Sources/DrumStyle.swift
.build/clip-test: Tests/Clip.swift $(CLIP_SOURCES) Sources/Bridge.h
	mkdir -p .build/modules
	swiftc -O -module-cache-path .build/modules -target $(ARCH)-apple-macosx14.0 -import-objc-header Sources/Bridge.h $(CLIP_SOURCES) Tests/Clip.swift -o $@

# Needs native macOS encoding services and FFmpeg. Does not open devices.
.PHONY: check-clip
check-clip: .build/clip-test
	@dir=$$(mktemp -d .build/movie.XXXXXXXX) && \
	  .build/clip-test "$$dir/sync.mp4" && python3 Tools/check_clip.py "$$dir/sync.mp4"

.PHONY: routes
routes: .build/routes
	.build/routes

.build/routes: Tests/Routes.swift Sources/Routing.swift Sources/DrumStyle.swift Sources/Bridge.h
	mkdir -p .build/modules
	swiftc -O -module-cache-path .build/modules -target $(ARCH)-apple-macosx14.0 -import-objc-header Sources/Bridge.h Sources/Routing.swift Sources/DrumStyle.swift Tests/Routes.swift -o $@

.PHONY: amp-test check-clip-rates package
amp-test: .build/amp-test
	.build/amp-test

.build/amp-test: Tests/Amp.cpp Sources/Audio.cpp $(OBJ)
	clang++ $(FLAGS) Tests/Amp.cpp $(filter-out .build/Audio.o,$(OBJ)) $(FW) -o $@

check-clip-rates: .build/clip-test
	@set -e; dir=$$(mktemp -d .build/rates.XXXXXXXX); \
	for rate in 44100 48000 88200 96000 176400 192000; do \
	  .build/clip-test "$$dir/$$rate.mp4" $$rate; \
	  python3 Tools/check_clip.py "$$dir/$$rate.mp4"; \
	done

package:
	sh Tools/package.sh
