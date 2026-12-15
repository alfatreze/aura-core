CXX ?= clang++
CXXFLAGS := -std=c++20 -O2 -g -Wall -Wextra -Werror -fsanitize=address,undefined -Iinclude

.PHONY: all test clean

all: test

tests/build/aura_core_tests: tests/aura_core_tests.cpp include/aura/*.hpp
	@mkdir -p tests/build
	$(CXX) $(CXXFLAGS) tests/aura_core_tests.cpp -o $@

test: tests/build/aura_core_tests
	./tests/build/aura_core_tests

clean:
	rm -rf tests/build build
