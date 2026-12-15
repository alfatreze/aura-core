CXX ?= clang++
CXXFLAGS := -std=c++20 -O2 -g -Wall -Wextra -Werror -fsanitize=address,undefined -Iinclude -MMD -MP

.PHONY: all test clean

all: test

tests/build/aura_core_tests: tests/aura_core_tests.cpp include/aura/*.hpp include/aura/*.h
	@mkdir -p tests/build
	$(CXX) $(CXXFLAGS) $< -o $@

-include tests/build/*.d

test: tests/build/aura_core_tests
	./tests/build/aura_core_tests

clean:
	rm -rf tests/build build
