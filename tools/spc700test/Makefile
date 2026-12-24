# Test runner for the SPC700 core: make, then ./spc700test -v .../v1/*.json
CXX ?= g++
CXXFLAGS ?= -O2 -std=c++17 -Wall

spc700test: main.cpp TestBus.hpp ../../source/SNES/SPC700.cpp ../../source/SNES/SPC700.hpp
	$(CXX) $(CXXFLAGS) -DSPC700_TEST_BUS='"../../tools/spc700test/TestBus.hpp"' -o $@ main.cpp ../../source/SNES/SPC700.cpp

clean:
	rm -f spc700test
