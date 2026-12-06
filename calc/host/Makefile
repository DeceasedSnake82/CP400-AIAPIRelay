# Host build: simulator (calculator app against a fake SDK) and unit tests.
#   make SDK_DIR=/path/to/hollyhock-3/sdk          (only the headers are used)
SDK_DIR ?= ../../.deps/hollyhock-3/sdk
CXX ?= g++
CXXFLAGS := -std=gnu++17 -O1 -g -Wall -Wextra -fno-exceptions -I$(SDK_DIR)/include -DCPCHAT_HOST
APP_SRC := ../app.cpp ../chat.cpp ../fonts.cpp ../osfix.cpp ../gfx.cpp ../keyboard.cpp ../link.cpp ../proto.cpp ../ui.cpp

all: cpchat_sim test_core test_osfix

cpchat_sim: host_main.cpp ../main.cpp $(APP_SRC) ../*.h
	$(CXX) $(CXXFLAGS) -Dmain=cpchat_main -c ../main.cpp -o main_sim.o
	$(CXX) $(CXXFLAGS) host_main.cpp $(APP_SRC) main_sim.o -o $@

test_core: test_core.cpp ../fonts.cpp ../chat.cpp ../proto.cpp ../gfx.cpp ../keyboard.cpp ../*.h
	$(CXX) $(CXXFLAGS) test_core.cpp ../fonts.cpp ../chat.cpp ../proto.cpp ../gfx.cpp ../keyboard.cpp -o $@

test_osfix: test_osfix.cpp ../osfix.cpp ../osfix.h
	$(CXX) $(CXXFLAGS) test_osfix.cpp ../osfix.cpp -o $@

test: test_core test_osfix
	./test_core
	./test_osfix

clean:
	rm -f cpchat_sim test_core test_osfix *.o

.PHONY: all clean test
