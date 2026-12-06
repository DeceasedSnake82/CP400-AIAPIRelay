# Builds ClaudeChat.hh3 for the fx-CP400 (Hollyhock-3).
# Needs the sh4a_nofpueb toolchain and a Hollyhock-3 SDK built from master (USB functions),
# see docs/BUILD.md. CI does all of this for you (.github/workflows/build.yml).
APP_NAME := ClaudeChat

ifndef SDK_DIR
$(error Set SDK_DIR to the built hollyhock-3 sdk folder (contains libsdk.a and include/))
endif

FUNCTION_FLAGS = -flto -ffat-lto-objects -ffunction-sections -fdata-sections -Os -gdwarf-5 \
                 -fno-asynchronous-unwind-tables -fno-unwind-tables
CXX      := sh4a_nofpueb-elf-g++
CXXFLAGS := $(FUNCTION_FLAGS) -std=gnu++17 -Wall -Wextra -fno-exceptions -fno-rtti -I $(SDK_DIR)/include/
LDFLAGS  := $(FUNCTION_FLAGS) -Wl,--gc-sections -L$(SDK_DIR)
STRIP    := sh4a_nofpueb-elf-strip
OBJDUMP  := sh4a_nofpueb-elf-objdump
NM       := sh4a_nofpueb-elf-nm

SOURCES := $(wildcard *.cpp)
OBJECTS := $(SOURCES:.cpp=.o)

all: $(APP_NAME).hh3

$(APP_NAME).elf: $(OBJECTS) $(SDK_DIR)/libsdk.a
	$(CXX) -Wl,-Map $@.map -o $@ $(LDFLAGS) $(OBJECTS) -lsdk

# The launcher copies the app to 0x8CFF0000 and RAM ends at 0x8D000000: code, constants and variables
# (everything up to _end) must fit in those 64 KB. Anything past it reads as zero on the calculator.
$(APP_NAME).hh3: $(APP_NAME).elf
	@end=$$($(NM) $< | awk '$$3 == "_end" { print $$1 }'); \
	  used=$$(( 0x$$end - 0x8CFF0000 )); \
	  echo "app image: $$used of 65536 bytes (code + data + bss)"; \
	  if [ $$used -gt 65536 ]; then echo "error: app is larger than 64 KB and will not work"; exit 1; fi
	$(STRIP) -o $@ $<

%.o: %.cpp *.h
	$(CXX) -c $< -o $@ $(CXXFLAGS)

# fails if software floating point crept in (there is no FPU)
fpucheck: $(APP_NAME).elf
	@! $(OBJDUMP) -t $< | grep -E '__(add|sub|mul|div)(sf|df)3|__float' && echo "no soft-float: ok"

clean:
	rm -f *.o $(APP_NAME).elf $(APP_NAME).elf.map $(APP_NAME).hh3

.PHONY: all clean fpucheck
