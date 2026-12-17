#---------------------------------------------------------------------------------
# miside_nx -- Nintendo Switch homebrew loader (wrapper port) for MiSide 1.3
# Unity 6000.6.4f1 / IL2CPP / arm64-v8a / Vulkan (Mesa NVK).
#
# Based on sd2-nx / cloverpit_nx / cwkingdom_nx so-loader lineage (MIT).
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITPRO)),)
$(error "Set DEVKITPRO in your environment. (export DEVKITPRO=/opt/devkitpro)")
endif
TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

TARGET      := miside_nx
APP_TITLE   := MiSide
APP_AUTHOR  := Bánh Mì
APP_VERSION := 1.0.1
APP_ICON    := $(TOPDIR)/temp/icon.jpg
export APP_TITLE APP_AUTHOR APP_VERSION APP_ICON
BUILD    := temp/build
SOURCES  := source
INCLUDES := source

# Mesa 26.2.4 NVK SDK (Vulkan + EGL + GLES)
MESA_SDK := $(DEVKITPRO)/mesa-switch-sdk/opt/devkitpro/portlibs/switch

ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

CFLAGS  := -g -Wall -O2 -ffunction-sections $(ARCH) $(DEFINES) \
           -DCRASH_LOG_PRINTF=crashPrintf -DCRASH_BT_DEPTH=24 \
           $(INCLUDE) -D__SWITCH__
CFLAGS  += -DLOAD_ADDRESS=0xC0000000
CXXFLAGS := $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++17
ASFLAGS  := -g $(ARCH)

LDFLAGS   = -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map) \
            -Wl,--wrap,malloc -Wl,--wrap,calloc -Wl,--wrap,realloc \
            -Wl,--wrap,memalign -Wl,--wrap,free

MESA_VK_LIBS := -lvulkan -lnvk -lnak -lnak_rs -lnil -llibnil_format_table \
                -lnir -lvtn -lcompiler -lcompiler_c_helpers -lvulkan_util \
                -lnouveau_horizon -lnouveau_ws -lnouveau_mme -lnvidia_headers_c \
                -lmesa_util -lmesa_util_c11 -lmesa_util_simd -lblake3 -lxmlconfig

LIBS := -lSDL2 \
        -Wl,--start-group $(MESA_VK_LIBS) -lGLESv2 -lEGL -lglapi -Wl,--end-group \
        -lexpat -lpng -lbz2 -lzstd -lz -lnx -lm -lstdc++

LIBDIRS := $(MESA_SDK) $(PORTLIBS) $(LIBNX)

ifneq (build,$(notdir $(CURDIR)))
export OUTPUT  := $(CURDIR)/temp/$(TARGET)
export TOPDIR  := $(CURDIR)
export VPATH   := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR := $(CURDIR)/$(BUILD)

CFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))

export LD := $(CXX)
export OFILES  := $(SFILES:.s=.o) $(CPPFILES:.cpp=.o) $(CFILES:.c=.o)
export INCLUDE := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                  -I$(MESA_SDK)/include \
                  -I$(PORTLIBS)/include -I$(PORTLIBS)/include/SDL2 \
                  -I$(LIBNX)/include -I$(CURDIR)/$(BUILD)
export LIBPATHS := -L$(MESA_SDK)/lib -L$(PORTLIBS)/lib -L$(LIBNX)/lib

.PHONY: all clean
all: $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
$(BUILD):
	@mkdir -p $@
clean:
	@rm -fr $(BUILD) temp/$(TARGET).nro temp/$(TARGET).nacp temp/$(TARGET).elf miside_nx/$(TARGET).nro
else
DEPENDS := $(OFILES:.o=.d)
NROFLAGS := --icon=$(APP_ICON) --nacp=$(OUTPUT).nacp
all : $(OUTPUT).nro
$(OUTPUT).nro : $(OUTPUT).elf $(OUTPUT).nacp
$(OUTPUT).elf : $(OFILES)
-include $(DEPENDS)
endif
