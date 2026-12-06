# Builds ClaudeChat.hh3 for the fx-CP400 (Hollyhock-3).
# Needs the sh4a_nofpueb toolchain and a Hollyhock-3 SDK built from master (USB functions),
# see docs/BUILD.md. CI does all of this for you (.github/workflows/build.yml).
APP_NAME := ClaudeChat

ifndef SDK_DIR
$(error Set SDK_DIR to the built hollyhock-3 sdk folder (contains libsdk.a and include/))
endif

FUNCTION_FLAGS = -flto -ffat-lto-objects -ffunction-sections -fdata-sections -O2 -gdwarf-5
CXX      := sh4a_nofpueb-elf-g++
CXXFLAGS := $(FUNCTION_FLAGS) -std=gnu++17 -Wall -Wextra -fno-exceptions -fno-rtti -I $(SDK_DIR)/include/
LDFLAGS  := $(FUNCTION_FLAGS) -Wl,--gc-sections -L$(SDK_DIR)
STRIP    := sh4a_nofpueb-elf-strip
OBJDUMP  := sh4a_nofpueb-elf-objdump

SOURCES := $(wildcard *.cpp)
OBJECTS := $(SOURCES:.cpp=.o)

all: $(APP_NAME).hh3

$(APP_NAME).elf: $(OBJECTS) $(SDK_DIR)/libsdk.a
	$(CXX) -Wl,-Map $@.map -o $@ $(LDFLAGS) $(OBJECTS) -lsdk

$(APP_NAME).hh3: $(APP_NAME).elf
	$(STRIP) -o $@ $<

%.o: %.cpp *.h
	$(CXX) -c $< -o $@ $(CXXFLAGS)

# fails if software floating point crept in (there is no FPU)
fpucheck: $(APP_NAME).elf
	@! $(OBJDUMP) -t $< | grep -E '__(add|sub|mul|div)(sf|df)3|__float' && echo "no soft-float: ok"

clean:
	rm -f *.o $(APP_NAME).elf $(APP_NAME).elf.map $(APP_NAME).hh3

.PHONY: all clean fpucheck
