# End-to-end test of the SNES sound side: make, then ./apu-test
CXX ?= g++
CXXFLAGS ?= -O2 -std=c++17 -Wall
SRC = main.cpp ../../source/SNES/APU.cpp ../../source/SNES/SPCBus.cpp \
      ../../source/SNES/SPC700.cpp ../../source/SNES/DSP.cpp

apu-test: $(SRC) $(wildcard ../../source/SNES/*.hpp)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC)

clean:
	rm -f apu-test
