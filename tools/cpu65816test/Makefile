# Test runner for the 65816 core: make, then ./cpu65816test -v .../v1/*.json
CXX ?= g++
CXXFLAGS ?= -O2 -std=c++17 -Wall

cpu65816test: main.cpp TestBus.hpp ../../source/SNES/CPU65816.cpp ../../source/SNES/CPU65816.hpp
	$(CXX) $(CXXFLAGS) -DCPU65816_TEST_BUS='"../../tools/cpu65816test/TestBus.hpp"' -o $@ main.cpp ../../source/SNES/CPU65816.cpp

clean:
	rm -f cpu65816test
