.PHONY: all install build upload clean compute_version update-index core-list

# use the arduino-cli that 'make install' put in ./bin (like on the CI runner)
# otherwise the one on the PATH. The shell resolves this when each command runs
# so it still finds one that 'make install' downloads partway through
ARDUINO_CLI_BIN = $$(if [ -x ./bin/arduino-cli ]; then echo ./bin/arduino-cli; else echo arduino-cli; fi)
ARDUINO_CLI = $(ARDUINO_CLI_BIN) --verbose

# Match your local Arduino build options exactly
BOARD = esp32:esp32:XIAO_ESP32C3:CDCOnBoot=default,PartitionScheme=huge_app,CPUFreq=160,FlashMode=qio,FlashFreq=80,FlashSize=4M,UploadSpeed=921600,DebugLevel=none,EraseFlash=none

# Pin esp32 core to match local
ESP32_CORE_VERSION = 3.0.4

# the serial port to upload to, by default the first connected esp32 that
# arduino-cli finds, override with: make upload PORT=/dev/ttyACM0
PORT ?= $(shell $(ARDUINO_CLI_BIN) board list 2>/dev/null | awk '/esp32/ { print $$1; exit }')
# extra esptool options for the upload, sometimes a chip hangs with the stub
# loader, to upload without it: make upload UPLOAD_FLAGS=--no-stub
UPLOAD_FLAGS ?=
PROJECT_NAME = VortexEngine/VortexEngine.ino
BUILD_PATH = build
CONFIG_FILE = $(HOME)/.arduino15/arduino-cli.yaml

# The branch/tag suffix for this device
BRANCH_SUFFIX=a

DEFINES=\
	-D VORTEX_VERSION_MAJOR=$(VORTEX_VERSION_MAJOR) \
	-D VORTEX_VERSION_MINOR=$(VORTEX_VERSION_MINOR) \
	-D VORTEX_BUILD_NUMBER=$(VORTEX_BUILD_NUMBER) \
	-D VORTEX_VERSION_NUMBER=$(VORTEX_VERSION_NUMBER) \
	-MMD -c

all: build

update-index:
	$(ARDUINO_CLI) core update-index

install:
	sudo apt-get update
	sudo apt-get install -y build-essential
	pip install pyserial
	mkdir -p $(HOME)/.arduino15

	# Install arduino-cli if missing
	if ! command -v $(ARDUINO_CLI) &> /dev/null ; then \
		curl -fsSL https://raw.githubusercontent.com/arduino/arduino-cli/master/install.sh | sudo sh ; \
	fi

	# Configure esp32 board manager URL
	echo 'board_manager: \n  additional_urls: \n    - https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json' | sudo tee $(CONFIG_FILE)

	$(ARDUINO_CLI) lib update-index
	$(ARDUINO_CLI) core update-index --config-file $(CONFIG_FILE)

	# Pin the esp32 core version to match local Arduino
	$(ARDUINO_CLI) core install esp32:esp32@$(ESP32_CORE_VERSION) --config-file $(CONFIG_FILE)

	# Pin FastLED as you already do
	$(ARDUINO_CLI) lib install FastLED@3.7.6

build: compute_version
	$(ARDUINO_CLI) compile --fqbn "$(BOARD)" "$(PROJECT_NAME)" \
		--config-file "$(CONFIG_FILE)" \
		--build-path "$(BUILD_PATH)" \
		--build-property compiler.cpp.extra_flags="$(DEFINES)" \
		--build-property compiler.c.extra_flags="$(DEFINES)"
	@echo "== Success building Axon v$(VORTEX_VERSION_NUMBER) =="

# uploads what 'make build' put in the build path
upload:
	$(eval PORT := $(PORT))
	@if [ -z "$(PORT)" ]; then echo "No esp32 found, plug it in or pass PORT=/dev/ttyACM0" ; exit 1 ; fi
	@if [ ! -d "$(BUILD_PATH)" ]; then echo "Nothing built yet, run 'make build' first" ; exit 1 ; fi
	@echo "Uploading to $(PORT)..."
	$(ARDUINO_CLI) upload -p "$(PORT)" --fqbn "$(BOARD)" --input-dir "$(BUILD_PATH)" --config-file "$(CONFIG_FILE)" \
		$(if $(UPLOAD_FLAGS),--upload-property "upload.flags=$(UPLOAD_FLAGS)")

core-list:
	$(ARDUINO_CLI) core list

clean:
	rm -rf "$(BUILD_PATH)"

compute_version:
	$(eval LATEST_TAG ?= $(shell git fetch --depth=1 origin +refs/tags/*:refs/tags/* &> /dev/null && git tag --list "*$(BRANCH_SUFFIX)" | sort -V | tail -n1))
	$(eval VORTEX_VERSION_MAJOR ?= $(shell echo $(LATEST_TAG) | cut -d. -f1))
	$(eval VORTEX_VERSION_MINOR ?= $(shell echo $(LATEST_TAG) | sed 's/$(BRANCH_SUFFIX)$$//' | cut -d. -f2))
	$(eval VORTEX_BUILD_NUMBER ?= $(shell git rev-list --count $(LATEST_TAG)..HEAD))
	$(eval VORTEX_VERSION_MAJOR := $(if $(VORTEX_VERSION_MAJOR),$(VORTEX_VERSION_MAJOR),1))
	$(eval VORTEX_VERSION_MINOR := $(if $(VORTEX_VERSION_MINOR),$(VORTEX_VERSION_MINOR),0))
	$(eval VORTEX_BUILD_NUMBER := $(if $(VORTEX_BUILD_NUMBER),$(VORTEX_BUILD_NUMBER),0))
	$(eval VORTEX_VERSION_NUMBER := $(VORTEX_VERSION_MAJOR).$(VORTEX_VERSION_MINOR).$(VORTEX_BUILD_NUMBER))

