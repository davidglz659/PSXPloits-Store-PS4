# PSXPloits Store - OpenOrbis PS4 package build
TITLE       := PSXPloits Store
VERSION     := 01.29
TITLE_ID    := PSXP00001
CONTENT_ID  := IV0000-PSXP00001_00-PSXPLOITSSTORE01
OUTPUT_PKG  := PSXPloits-Store-v$(VERSION).pkg

TOOLCHAIN   := $(OO_PS4_TOOLCHAIN)
PROJDIR     := src
INTDIR      := build
CDIR        := linux
UNAME_S     := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
CDIR        := macos
endif

PKGTOOL     ?= $(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core

CC          := clang
CXX         := clang++
LD          := ld.lld
HOST_CXX    ?= c++
ifeq ($(UNAME_S),Darwin)
CC          := /usr/local/opt/llvm/bin/clang
CXX         := /usr/local/opt/llvm/bin/clang++
LD          := /usr/local/opt/llvm/bin/ld.lld
endif

LIBS := -lc -lkernel -lc++ -lSceUserService -lSceSystemService -lSceSysmodule \
        -lSceNet -lSceSsl -lSceHttp -lSceVideoOut \
        -lSceAudioOut -lScePad -lSDL2
CFLAGS   := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -c -DORBIS -D_GNU_SOURCE \
            -isysroot $(TOOLCHAIN) -isystem $(TOOLCHAIN)/include
CXXFLAGS := $(CFLAGS) -std=c++11 -DPSXP_VERSION=\"$(VERSION)\" -MMD -MP -isystem $(TOOLCHAIN)/include/c++/v1
LDFLAGS  := -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x --eh-frame-hdr \
            -L$(TOOLCHAIN)/lib $(LIBS) $(TOOLCHAIN)/lib/crt1.o

# Older repository checkouts may still contain the retired native installer.
CPPFILES := $(filter-out $(PROJDIR)/pkg_installer.cpp,$(wildcard $(PROJDIR)/*.cpp))
OBJS     := $(patsubst $(PROJDIR)/%.cpp,$(INTDIR)/%.o,$(CPPFILES))
DEPS     := $(OBJS:.o=.d)
PACKAGE_ASSETS := catalog.json assets/cacert.pem assets/font.bmp assets/store-url.txt assets/brand.png assets/TurboDL-MIT.txt
RUNTIME_MODULES := sce_module/libSceFios2.prx sce_module/libc.prx
PACKAGE_FILES := eboot.bin sce_sys/about/right.sprx sce_sys/param.sfo sce_sys/icon0.png \
                 $(RUNTIME_MODULES) $(PACKAGE_ASSETS)
MODULE_DATA := $(TOOLCHAIN)/src/modules
HOST_TEST := $(INTDIR)/host-contract-tests
HOST_TEST_SOURCES := tests/contract_tests.cpp src/catalog.cpp src/package_verify.cpp \
                     src/sha256.cpp src/pem_bundle.cpp src/store_catalog.cpp

.DEFAULT_GOAL := all
-include $(DEPS)

.PHONY: all clean prepare validate validate-maintained host-tests
all: validate $(OUTPUT_PKG)

validate:
	python3 scripts/validate_catalog.py catalog/catalog.json

validate-maintained: validate

host-tests: $(INTDIR)/video-tests $(HOST_TEST) $(INTDIR)/store-tests $(INTDIR)/runtime-tests $(INTDIR)/activity-tests $(INTDIR)/cover-tests $(INTDIR)/download-tests
	$(INTDIR)/video-tests
	$(HOST_TEST)
	$(INTDIR)/store-tests
	$(INTDIR)/runtime-tests
	$(INTDIR)/activity-tests
	$(INTDIR)/cover-tests
	$(INTDIR)/download-tests
	bash tests/probar-descargas.sh
	python3 -m unittest discover -s tests -p 'test_*.py'

$(INTDIR)/video-tests: tests/video_tests.cpp tests/mock/SDL2/SDL.h src/store_video.hpp | $(INTDIR)
	$(HOST_CXX) -std=c++11 -Wall -Wextra -Werror -Itests/mock -Isrc -o $@ tests/video_tests.cpp

$(HOST_TEST): $(HOST_TEST_SOURCES) src/file_length.hpp src/catalog.hpp src/mini_json.hpp src/package_verify.hpp \
              src/sha256.hpp src/pem_bundle.hpp src/embedded_ca_bundle.hpp | $(INTDIR)
	$(HOST_CXX) -std=c++11 -Wall -Wextra -Werror -Isrc -o $@ $(HOST_TEST_SOURCES)

$(INTDIR)/store-tests: tests/store_tests.cpp src/catalog.cpp src/store_catalog.cpp src/catalog.hpp src/store_catalog.hpp | $(INTDIR)
	$(HOST_CXX) -std=c++11 -Wall -Wextra -Werror -Isrc -o $@ tests/store_tests.cpp src/catalog.cpp src/store_catalog.cpp

$(INTDIR)/runtime-tests: tests/runtime_tests.cpp src/store_runtime.cpp src/store_view.cpp src/store_activity.cpp src/catalog.cpp src/store_catalog.cpp src/store_runtime.hpp src/store_view.hpp src/store_activity.hpp | $(INTDIR)
	$(HOST_CXX) -std=c++11 -Wall -Wextra -Werror -Isrc -DPSXP_VERSION=\"$(VERSION)\" -o $@ tests/runtime_tests.cpp src/store_runtime.cpp src/store_view.cpp src/store_activity.cpp src/catalog.cpp src/store_catalog.cpp

$(INTDIR)/activity-tests: tests/activity_tests.cpp src/store_activity.cpp src/store_runtime.cpp src/store_catalog.cpp src/store_view.cpp src/catalog.cpp src/store_activity.hpp src/store_view.hpp | $(INTDIR)
	$(HOST_CXX) -std=c++11 -Wall -Wextra -Werror -Isrc -DPSXP_VERSION=\"$(VERSION)\" -o $@ tests/activity_tests.cpp src/store_activity.cpp src/store_runtime.cpp src/store_catalog.cpp src/store_view.cpp src/catalog.cpp

$(INTDIR)/cover-tests: tests/cover_tests.cpp src/cover_image.cpp src/cover_image.hpp src/navigation.hpp src/stb_image.h src/store_view.cpp src/store_runtime.cpp src/store_activity.cpp src/catalog.cpp src/store_catalog.cpp | $(INTDIR)
	$(HOST_CXX) -std=c++11 -Wall -Wextra -Isrc -o $@ tests/cover_tests.cpp src/cover_image.cpp src/store_view.cpp src/store_runtime.cpp src/store_activity.cpp src/catalog.cpp src/store_catalog.cpp

prepare: sce_sys/about/right.sprx sce_sys/icon0.png $(RUNTIME_MODULES) $(PACKAGE_ASSETS)

catalog.json: catalog/catalog.json
	cp $< $@

$(INTDIR):
	mkdir -p $(INTDIR)

$(INTDIR)/%.o: $(PROJDIR)/%.cpp Makefile | $(INTDIR)
	$(CXX) $(CXXFLAGS) -o $@ $<

eboot.bin: $(OBJS) scripts/check_services.py Makefile
	$(LD) $(OBJS) -o $(INTDIR)/PSXPloitsStore.elf $(LDFLAGS)
	$(TOOLCHAIN)/bin/$(CDIR)/create-fself -in=$(INTDIR)/PSXPloitsStore.elf \
		-out=$(INTDIR)/PSXPloitsStore.oelf --eboot eboot.bin --paid 0x3800000000000011

.PHONY: verify-services
verify-services: eboot.bin
	python3 scripts/check_services.py $(INTDIR)/PSXPloitsStore.elf eboot.bin

sce_sys/about/right.sprx:
	mkdir -p sce_sys/about
	cp $(MODULE_DATA)/right.sprx $@

sce_module/libSceFios2.prx:
	mkdir -p sce_module
	cp $(MODULE_DATA)/libSceFios2.prx $@

sce_module/libc.prx:
	mkdir -p sce_module
	cp $(MODULE_DATA)/libc.prx $@

sce_sys/icon0.png: tools/generate_icon.py assets/icon0.png
	mkdir -p sce_sys
	python3 tools/generate_icon.py $@

sce_sys/param.sfo: Makefile
	mkdir -p sce_sys
	rm -f $@
	"$(PKGTOOL)" sfo_new $@
	"$(PKGTOOL)" sfo_setentry $@ APP_TYPE --type Integer --maxsize 4 --value 1
	"$(PKGTOOL)" sfo_setentry $@ APP_VER --type Utf8 --maxsize 8 --value '$(VERSION)'
	"$(PKGTOOL)" sfo_setentry $@ ATTRIBUTE --type Integer --maxsize 4 --value 32
	"$(PKGTOOL)" sfo_setentry $@ CATEGORY --type Utf8 --maxsize 4 --value 'gde'
	"$(PKGTOOL)" sfo_setentry $@ CONTENT_ID --type Utf8 --maxsize 48 --value '$(CONTENT_ID)'
	"$(PKGTOOL)" sfo_setentry $@ DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
	"$(PKGTOOL)" sfo_setentry $@ SYSTEM_VER --type Integer --maxsize 4 --value 0
	"$(PKGTOOL)" sfo_setentry $@ TITLE --type Utf8 --maxsize 128 --value '$(TITLE)'
	"$(PKGTOOL)" sfo_setentry $@ TITLE_ID --type Utf8 --maxsize 12 --value '$(TITLE_ID)'
	"$(PKGTOOL)" sfo_setentry $@ VERSION --type Utf8 --maxsize 8 --value '$(VERSION)'

pkg.gp4: validate prepare verify-services eboot.bin sce_sys/param.sfo $(PACKAGE_ASSETS)
	$(TOOLCHAIN)/bin/$(CDIR)/create-gp4 -out $@ --content-id=$(CONTENT_ID) --files "$(PACKAGE_FILES)"

$(CONTENT_ID).pkg: pkg.gp4
	"$(PKGTOOL)" pkg_build $< .

$(OUTPUT_PKG): $(CONTENT_ID).pkg
	cp $< $@

clean:
	rm -rf $(INTDIR) eboot.bin pkg.gp4 $(CONTENT_ID).pkg $(OUTPUT_PKG) sce_sys sce_module catalog.json

# Local HTTP and filesystem regression tests. No PS4 SDK or network required.
MOCK_DOWNLOAD_SOURCES := tests/download_tests.cpp src/http_client.cpp src/turbodl_download.cpp src/catalog.cpp src/package_verify.cpp src/sha256.cpp src/store_activity.cpp src/store_catalog.cpp src/store_runtime.cpp src/pem_bundle.cpp
$(INTDIR)/download-tests: $(MOCK_DOWNLOAD_SOURCES) src/network_module.hpp src/file_length.hpp src/turbodl_download.hpp $(wildcard tests/mock/orbis/*.h) | $(INTDIR)
	$(HOST_CXX) -std=c++11 -Wall -Wextra -DORBIS -Itests/mock -Isrc -pthread -o $@ $(MOCK_DOWNLOAD_SOURCES)
