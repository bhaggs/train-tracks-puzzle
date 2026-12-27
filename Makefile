# make           the app: build/train-tracks-puzzle/ is the folder for the card
# make test      the host tests and the screen tests, in parallel with -j
# make release   test, then refresh the Plugin Hub folder and zip it (scripts/release.sh runs this)
# make bank      remake puzzles.bin (about a minute; needed only when the generator changes)
TOOLS = .tools
ZIG = $(TOOLS)/zig/ziglang/zig
DSN = $(TOOLS)/bin/dsn
SDK = third_party/dessen/sdk
VM = third_party/dessen/vm
CORE = $(wildcard src/core/*.h src/app/*.h)
export ZIG_GLOBAL_CACHE_DIR = $(CURDIR)/build/zig-cache
export ZIG_LOCAL_CACHE_DIR = $(CURDIR)/build/zig-cache

# Freestanding RV32IM, as every dessen reader runs.
APPFLAGS = -target riscv32-freestanding-none -mcpu=generic_rv32+m -mabi=ilp32 -Os \
           -ffreestanding -fno-builtin -fno-sanitize=all -ffunction-sections -fdata-sections \
           -Wall -Wextra -Isrc/shim -Isrc/core -Isrc/app -isystem $(SDK)
CXXFLAGS_APP = -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics
HOST = $(CXX) -std=c++17 -O2 -Wall -Wextra -Isrc/core -Isrc/app -Itests

CARD = build/train-tracks-puzzle
# What Plugin Hub installs. device.json and the two .md files are kept there; the
# rest is copied in by make release.
PLUGIN = train-tracks-puzzle.crosspoint-plugin
CARD_FILES = app.bin manifest.json puzzles.bin device.json README.md DETAILS.md
HOST_TESTS = test_traintracks test_generator test_game

.PHONY: all test release zip check-release bank clean screens test-bank test-app $(HOST_TESTS:%=run-%)
all: $(CARD_FILES:%=$(CARD)/%)

$(ZIG) $(DSN):
	scripts/bootstrap.sh

build/crt0.o: $(SDK)/crt0.S | $(ZIG)
	@mkdir -p build
	$(ZIG) cc $(APPFLAGS) -c $< -o $@
build/rt.o: $(SDK)/rt.c | $(ZIG)
	@mkdir -p build
	$(ZIG) cc $(APPFLAGS) -c $< -o $@
build/main.o: src/app/main.cpp $(CORE) $(wildcard src/shim/*) | $(ZIG)
	@mkdir -p build
	$(ZIG) c++ $(APPFLAGS) $(CXXFLAGS_APP) -c $< -o $@
build/app.elf: build/crt0.o build/rt.o build/main.o
	$(ZIG) cc $(APPFLAGS) -nostdlib -Wl,--gc-sections -T $(SDK)/app.ld $^ -o $@
$(CARD)/app.bin: build/app.elf
	@mkdir -p $(CARD)
	$(ZIG) objcopy -O binary $< $@
	@wc -c $@
$(CARD)/manifest.json: app.json
	@mkdir -p $(CARD)
	grep -v '"$$schema"' $< > $@
$(CARD)/puzzles.bin: puzzles.bin
	@mkdir -p $(CARD)
	cp $< $@
$(CARD)/%: $(PLUGIN)/%
	@mkdir -p $(CARD)
	cp $< $@

release: test
	cp $(CARD)/app.bin $(CARD)/manifest.json $(CARD)/puzzles.bin $(PLUGIN)/
	$(MAKE) zip

# The committed plugin, as a folder to copy to a card.
zip:
	rm -rf build/zip build/train-tracks-puzzle.zip
	mkdir -p build/zip/train-tracks-puzzle
	cp $(CARD_FILES:%=$(PLUGIN)/%) build/zip/train-tracks-puzzle/
	cd build/zip && zip -qX ../train-tracks-puzzle.zip $(CARD_FILES:%=train-tracks-puzzle/%)

# Fails unless the committed plugin is what this code builds, at version TAG.
check-release: all
	@for f in $(CARD_FILES); do cmp $(CARD)/$$f $(PLUGIN)/$$f || exit 1; done
	@grep -q '"version": "$(TAG:v%=%)"' $(PLUGIN)/manifest.json || { echo "manifest.json is not version $(TAG)"; exit 1; }

bank:
	@mkdir -p build
	$(HOST) tools/make_bank.cpp -o build/make_bank
	build/make_bank puzzles.bin 10000

test: $(HOST_TESTS:%=run-%) test-bank test-app screens
$(HOST_TESTS:%=run-%): run-%: tests/%.cpp $(CORE)
	@mkdir -p build
	$(HOST) -Werror $< -o build/$*
	build/$*
test-bank: tests/test_bank.cpp puzzles.bin
	@mkdir -p build
	$(HOST) -Werror $< -o build/test_bank
	build/test_bank puzzles.bin
test-app: all tests/test_app.cpp
	$(CC) -O2 -I$(VM) -c $(VM)/dessen_vm.c -o build/vm-host.o
	$(HOST) -Werror -I$(SDK) -I$(VM) tests/test_app.cpp build/vm-host.o -o build/test_app
	build/test_app $(CARD)/app.bin puzzles.bin
screens: all tests/make_fixtures.cpp | $(DSN)
	$(HOST) -Werror tests/make_fixtures.cpp -o build/make_fixtures
	build/make_fixtures puzzles.bin tests/fixtures
	$(DSN) test --app . $(CARD)/app.bin tests/train-tracks.scenarios

clean:
	rm -rf build tests/fixtures
