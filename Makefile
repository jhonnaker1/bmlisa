#
# Makefile for the BMLisa kernel image.
#
# Run ./make_all.sh once first; it builds circle-stdlib and then this.
# After that "make" rebuilds the kernel image for the board circle-stdlib is
# built for: kernel7.img (Pi 2), kernel8-32.img (Pi 3), kernel8-rpi4.img
# (Pi 4, 64-bit) or kernel_2712.img (Pi 5, 64-bit).
# ./build_sdcard.sh stages everything for the SD card in build/sdcard.
#

ROOT := $(CURDIR)

ifeq ($(wildcard third_party/circle-stdlib/Config.mk),)
$(error circle-stdlib is not configured. Run ./make_all.sh first)
endif

include third_party/circle-stdlib/Config.mk
# RASPPI (the board) is in Circle's own Config.mk, which circle-stdlib's
# configure writes and Circle's Rules.mk reads; it's needed here first to
# pick the board's display and sound code.
include $(CIRCLEHOME)/Config.mk

BMLISA_VERSION ?= $(shell tools/version.sh --semver)
BMLISA_GIT ?= $(shell tools/version.sh --git)
IDLE := third_party/idle
MUSASHI := third_party/musashi
IDLE_VERSION := 0.10
MUSASHI_VERSION := $(shell sed -n 's/^ *Version \([0-9.]*\).*/\1/p' $(MUSASHI)/readme.txt | head -1)

include src/port/idle.mk
# zlib: screen captures and release zips.
include src/port/zlib.mk

BUILD := build
# m68kmake writes Musashi's opcode tables; it runs on the computer doing the
# build, so it is built with that computer's compiler.
HOSTCC ?= cc

# The emulation: IDLE, Musashi, and BMLisa's files that use their headers
# (src/port/idle.mk), compiled into build/ so the sources stay clean.
EMU_OBJS := $(addprefix $(BUILD)/idle/,$(IDLE_SRCS:.c=.o)) \
            $(addprefix $(BUILD)/musashi/,$(MUSASHI_SRCS:.c=.o) $(MUSASHI_GEN_SRCS:.c=.o)) \
            $(BUILD)/port/lisa_cpu.o $(BUILD)/port/lisa_nofpu.o \
            $(BUILD)/port/lisa.o $(BUILD)/port/scc.o
EMU_LIB := $(BUILD)/libidle.a
ZLIB := third_party/zlib
ZLIB_OBJS := $(addprefix $(BUILD)/zlib/,$(ZLIB_SRCS:.c=.o))
ZLIB_LIB := $(BUILD)/libz.a

OBJS = src/main.o src/kernel.o src/logging.o src/options.o \
       src/port/platform.o src/port/keymap.o src/port/menu.o src/port/osd.o \
       src/port/fswrap.o src/port/usbsticks.o src/port/bigalloc.o src/bigalloc_size.o \
       src/port/screen_capture.o src/port/webjob.o src/port/media.o \
       src/port/profiles.o \
       src/network.o src/network_time_sync.o \
       src/webui/webui.o src/webui/webui_http.o src/webui/webui_fs.o \
       src/webui/webui_machine.o src/webui/webui_jobs.o \
       src/webui/webui_assets.o \
       src/sdcard/sd_fs_fatfs.o src/sdcard/sd_fs_file.o

# The updater (src/update/) is built in when updater.cfg says updater = on
# or kernel_only; otherwise a stub whose two entry points do nothing (see
# docs/BUILDING.md).
UPDATER_KERNEL := $(shell python3 tools/update/updater_cfg.py kernel 2>/dev/null)
ifeq ($(UPDATER_KERNEL),yes)
OBJS += src/update/update_boot.o src/update/update_view.o src/update/update_host.o \
        src/update/update_apply.o src/update/update_plan.o src/update/update_manifest.o \
        src/update/update_zip.o src/update/update_hash.o
else
OBJS += src/update/update_stub.o
endif

# Display and sound. The Pi 2 and 3 use the VideoCore through VCHIQ
# (dispmanx, from BMC64); the Pi 4 and 5 use Circle's framebuffer and HDMI
# sound drivers (src/av/, shared by both; see docs/PI4.md and docs/PI5.md).
ifneq ($(filter 4 5,$(RASPPI)),)
OBJS += src/av/video.o src/av/sound.o src/av/hdmisound.o src/av/scaler.o \
        src/kms/common/filter.o src/kms/common/modes.o \
        src/v3d/gpu.o src/v3d/draw.o src/v3d/crt.o \
        src/v3d/shaders.o
# The direct display driver: the Pi 4's (src/kms/pi4/) or the Pi 5's
# (src/kms/pi5/), with shared filter kernels and mode calculations.
ifeq ($(RASPPI),4)
OBJS += src/kms/pi4/dlist.o src/kms/pi4/hvs.o src/kms/pi4/display.o \
        src/kms/pi4/phy.o src/kms/pi4/modeset.o
else
OBJS += src/kms/pi5/dlist.o src/kms/pi5/hvs.o src/kms/pi5/display.o \
        src/kms/pi5/phy.o src/kms/pi5/modeset.o \
        src/pi45/board.o src/pi45/fan.o
endif
# Smooth scaling and the CRT shader are drawn by the ARM: -O3 lets GCC turn
# their per-pixel loops into NEON code (tools/pi4scaler tests the same).
src/av/scaler.o: OPTIMIZE = -O3
else
OBJS += src/fbl.o src/crt_pi_idx.o src/crt_pi_rgb.o src/vchiqsound.o \
        src/vchiqsoundbasedevice.o
endif

include $(CIRCLEHOME)/Rules.mk

INCLUDE := $(CIRCLE_STDLIB_INCLUDES) $(INCLUDE) -I $(CIRCLEHOME)/addon/fatfs

# See src/port/fswrap.c
LDFLAGS += --wrap=stat --wrap=lstat --wrap=open --wrap=fopen --wrap=opendir \
           --wrap=readdir --wrap=closedir --wrap=unlink --wrap=rename --wrap=mkdir
# See src/port/bigalloc.c
LDFLAGS += --wrap=malloc --wrap=free --wrap=calloc --wrap=realloc

VERSION_DEFINES = -DBMLISA_VERSION=\"$(BMLISA_VERSION)\" \
                  -DBMLISA_GIT=\"$(BMLISA_GIT)\" -DIDLE_VERSION=\"$(IDLE_VERSION)\" \
                  -DMUSASHI_VERSION=\"$(MUSASHI_VERSION)\"
CFLAGS += $(VERSION_DEFINES)
CPPFLAGS += $(VERSION_DEFINES)

src/port/%.o src/port/%.d: CFLAGS += -I src/port -I $(ZLIB) -std=gnu11
src/update/%.o src/update/%.d: CFLAGS += -std=gnu11 -I $(ZLIB)

# Musashi, with BMLisa's settings (src/port/bmlisa_m68kconf.h) and the
# opcode tables m68kmake wrote.
MUSASHI_FLAGS = -I $(BUILD)/musashi -I $(MUSASHI) -I src/port $(MUSASHI_CFLAGS)
# IDLE's files, and BMLisa's that use its headers, as IDLE builds them (as
# C++); src/port/idle/cpu first, for "../cpu/m68k.h" (src/port/idle/README.md).
IDLE_FLAGS = -I src/port/idle/cpu -I src/port/idle -I $(IDLE) -I src/port -I third_party \
             -DMUSASHI_CNF='"bmlisa_m68kconf.h"' -include src/port/idle_port.h

$(BUILD)/musashi/m68kmake: $(MUSASHI)/m68kmake.c
	@mkdir -p $(dir $@)
	@echo "  HOSTCC $<"
	@$(HOSTCC) -O1 -w -o $@ $<

$(BUILD)/musashi/m68kops.c $(BUILD)/musashi/m68kops.h: $(BUILD)/musashi/m68kmake $(MUSASHI)/m68k_in.c
	@echo "  GEN   $(BUILD)/musashi/m68kops.c"
	@$< $(BUILD)/musashi $(MUSASHI)/m68k_in.c > /dev/null

$(BUILD)/musashi/m68kops.o: $(BUILD)/musashi/m68kops.c src/port/bmlisa_m68kconf.h
	@echo "  CC    $<"
	@$(CC) $(CFLAGS) $(MUSASHI_FLAGS) -c -o $@ $<

$(BUILD)/musashi/%.o: $(MUSASHI)/%.c $(BUILD)/musashi/m68kops.h src/port/bmlisa_m68kconf.h
	@mkdir -p $(dir $@)
	@echo "  CC    $<"
	@$(CC) $(CFLAGS) $(MUSASHI_FLAGS) -c -o $@ $<

$(BUILD)/port/lisa_cpu.o $(BUILD)/port/lisa_nofpu.o: $(BUILD)/port/%.o: src/port/%.c \
		src/port/idle/cpu/lisa_cpu.h src/port/bmlisa_m68kconf.h $(BUILD)/musashi/m68kops.h
	@mkdir -p $(dir $@)
	@echo "  CC    $<"
	@$(CC) $(CFLAGS) $(MUSASHI_FLAGS:-w=) -I third_party -c -o $@ $<

$(BUILD)/port/%.o: src/port/%.cpp src/port/lisa.h src/port/idle_port.h
	@mkdir -p $(dir $@)
	@echo "  CPP   $<"
	@$(CPP) $(CPPFLAGS) $(IDLE_FLAGS) -c -o $@ $<

$(BUILD)/idle/%.o: $(IDLE)/%.c src/port/idle_port.h
	@mkdir -p $(dir $@)
	@echo "  CPP   $<"
	@$(CPP) $(CPPFLAGS) $(IDLE_FLAGS) $(IDLE_CFLAGS) -c -o $@ $<

$(EMU_LIB): $(EMU_OBJS)
	@echo "  AR    $@"
	@rm -f $@
	@$(AR) cr $@ $(EMU_OBJS)

# zlib, with its own options (zlib.mk). A static pattern rule, so that
# Circle's own %.o: %.c (Rules.mk) isn't tried first.
$(ZLIB_OBJS): $(BUILD)/zlib/%.o: $(ZLIB)/%.c
	@mkdir -p $(dir $@)
	@echo "  CC    $<"
	@$(CC) $(CFLAGS) $(ZLIB_CFLAGS) -c -o $@ $<

$(ZLIB_LIB): $(ZLIB_OBJS)
	@echo "  AR    $@"
	@rm -f $@
	@$(AR) cr $@ $(ZLIB_OBJS)

# The web UI's pages are compiled in. Regenerate them when they change, or
# when the Update page's settings (updater.cfg) or its list of official
# releases (release/release_digests.txt) do.
WEBUI_ASSETS = $(shell find src/webui/assets -type f)
src/webui/webui_assets.c: $(WEBUI_ASSETS) tools/gen_webui_assets.py \
                          release/release_digests.txt $(wildcard updater.cfg)
	@echo "  GEN   $@"
	@python3 tools/gen_webui_assets.py

$(TARGET).img: $(EMU_LIB) $(ZLIB_LIB)

ifneq ($(filter 4 5,$(RASPPI)),)
VIDEOCORE_LIBS :=
else
VIDEOCORE_LIBS := \
	$(CIRCLEHOME)/addon/vc4/vchiq/libvchiq.a \
	$(CIRCLEHOME)/addon/vc4/interface/bcm_host/libbcm_host.a \
	$(CIRCLEHOME)/addon/vc4/interface/khronos/libkhrn_client.a \
	$(CIRCLEHOME)/addon/vc4/interface/vmcs_host/libvmcs_host.a \
	$(CIRCLEHOME)/addon/vc4/interface/vcos/libvcos.a \
	$(CIRCLEHOME)/addon/linux/liblinuxemu.a
endif

LIBS := $(EMU_LIB) $(ZLIB_LIB) \
	$(CIRCLE_STDLIB_INSTALL_DIR)/lib/libm.a \
	$(CIRCLE_STDLIB_INSTALL_DIR)/lib/libc.a \
	$(CIRCLE_STDLIB_INSTALL_DIR)/lib/libcirclenewlib.a \
	$(CIRCLEHOME)/addon/SDCard/libsdcard.a \
	$(CIRCLEHOME)/lib/usb/libusb.a \
	$(CIRCLEHOME)/lib/input/libinput.a \
	$(CIRCLEHOME)/addon/fatfs/libfatfs.a \
	$(CIRCLEHOME)/lib/fs/libfs.a \
	$(CIRCLEHOME)/lib/net/libnet.a \
	$(CIRCLEHOME)/addon/wlan/hostap/wpa_supplicant/libwpa_supplicant.a \
	$(CIRCLEHOME)/addon/wlan/libwlan.a \
	$(VIDEOCORE_LIBS) \
	$(CIRCLEHOME)/lib/sound/libsound.a \
	$(CIRCLEHOME)/lib/sched/libsched.a \
	$(CIRCLEHOME)/lib/libcircle.a

EXTRACLEAN += $(OBJS) src/*.o src/port/*.d src/*.d src/webui/*.d src/sdcard/*.d \
              src/av/*.o src/av/*.d src/kms/common/*.o src/kms/common/*.d \
              src/kms/pi4/*.o src/kms/pi4/*.d \
              src/kms/pi5/*.o src/kms/pi5/*.d src/v3d/*.o src/v3d/*.d \
              src/pi45/*.o src/pi45/*.d src/update/*.o src/update/*.d
.PHONY: distclean

distclean: clean
	rm -rf $(BUILD)

-include $(DEPS)
