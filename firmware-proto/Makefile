# Native tests for the portable core logic (lib/core). No PlatformIO needed.
# C++11, because that is what the Arduino SAMD core compiles with.

CXX ?= c++
CXXFLAGS ?= -std=c++11 -O1 -g -Wall -Wextra -Werror -Wno-unused-parameter
BUILD := build

CORE_SRC := $(wildcard lib/core/*.cpp)
TEST_SRC := test/native/test_core.cpp

.PHONY: test clean

test: $(BUILD)/test_core
	./$(BUILD)/test_core

$(BUILD)/test_core: $(CORE_SRC) $(TEST_SRC) $(wildcard lib/core/*.h)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -Ilib/core $(CORE_SRC) $(TEST_SRC) -o $@

clean:
	rm -rf $(BUILD)
