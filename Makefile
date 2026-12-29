CXX ?= g++
CXXFLAGS ?= -O2 -g
FLAGS = -std=c++17 -Wall -Wextra -Wpedantic -pthread -Isrc

.PHONY: all clean
all: build/netwatch
build/netwatch: src/main.cpp src/client.hpp src/model.hpp
	mkdir -p build
	$(CXX) $(FLAGS) $(CXXFLAGS) $< -o $@ -lnetsnmp
build/unit: tests/unit.cpp src/model.hpp
	mkdir -p build
	$(CXX) $(FLAGS) $(CXXFLAGS) $< -o $@
clean:
	rm -rf build

.PHONY: demo test
demo: build/netwatch
	python3 lab/demo.py
test: build/netwatch build/unit
	./build/unit
	python3 tests/integration.py
