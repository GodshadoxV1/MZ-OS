# MZ-OS userland: the MZ-OS shell (launcher + V2 layer, C) compiled into
# the userland, and its host (host.cpp). play/ and v2/ point to the project's
# firmware sources (firmware/mz-play-source-v1, firmware/v2): the same
# sources build the .nwa app and this userland (STI_USERLAND=1).

_mz_launcher := apps.c compat.c flash.c font_data.c games.c gfx.c home.c \
  icons.c inflate.c live.c main.c matrices.c hacker.c pack.c platform.c settings.c mz.c \
  mz_assets.c storage.c sys.c ui.c xfont.c
_mz_v2 := calendar.c clock.c config.c control_center.c crypto.c files.c \
  eye.c gfx_adapt.c hacktools.c home_os.c input_pi.c maths.c pin.c pin_screen.c stimg.c terminal.c banner.c tama.c

_mz_c := $(addprefix $(PATH_apps)/mz/play/launcher/src/,$(_mz_launcher)) \
  $(addprefix $(PATH_apps)/mz/v2/src/,$(_mz_v2))

STI_TARGET_n0110 := 110
STI_TARGET_n0115 := 115
STI_TARGET_n0120 := 120
MZ_VERSION ?= 2.2.0

ifneq ($(filter device simulator,$(PLATFORM_TYPE)),)
SOURCES_apps += $(addsuffix :-test,$(PATH_apps)/mz/host.cpp $(_mz_c))

$(call all_objects_for,$(_mz_c)): CFLAGS += -std=gnu11 -DSTI_USERLAND=1 \
  -DSTI_TARGET=$(or $(STI_TARGET_$(PLATFORM)),0) -DNP_VERSION='"$(MZ_VERSION)"' \
  -I$(PATH_apps)/mz/play/launcher/src -I$(PATH_apps)/mz/v2/include \
  -I$(PATH_apps)/../eadk/include/eadk -include sti_libc_compat.h \
  -Wno-unused-parameter -Wno-unused-function -Wno-sign-compare -Wno-missing-field-initializers
$(call all_objects_for,$(PATH_apps)/mz/host.cpp): CXXFLAGS += \
  -I$(PATH_apps)/mz -I$(PATH_apps)/../eadk/include/eadk
ifeq ($(PLATFORM_TYPE),simulator)
# the simulator (to try the shell on a computer): EADK's device API, no external apps
$(call all_objects_for,$(_mz_c) $(PATH_apps)/mz/host.cpp): SFLAGS += -DPLATFORM_DEVICE=1 -DSTI_SIMULATOR=1
# (the simulator's own EADK, for .nwb apps, defines the same functions: the shell's come first)
LDFLAGS += -Wl,--allow-multiple-definition
endif
endif
