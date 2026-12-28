# Headless WarpSNES: run a ROM for some frames, save screenshots (PNG) and
# frame hashes, with scripted button presses. make, then ./snes-run
CXX ?= g++
CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra
CORE = ../../source/SNES
SRC = main.cpp $(CORE)/WarpSNES.cpp $(CORE)/Cartridge.cpp $(CORE)/Bus.cpp \
      $(CORE)/CPU65816.cpp $(CORE)/PPU.cpp $(CORE)/APU.cpp $(CORE)/SPCBus.cpp \
      $(CORE)/SPC700.cpp $(CORE)/DSP.cpp $(CORE)/DSP1.cpp $(CORE)/SDD1.cpp $(CORE)/Cx4.cpp $(CORE)/SuperFX.cpp $(CORE)/SA1.cpp \
      $(CORE)/NECDSP.cpp $(CORE)/SPC7110.cpp $(CORE)/OBC1.cpp $(CORE)/SRTC.cpp

snes-run: $(SRC) $(wildcard $(CORE)/*.hpp)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC) -lpthread

clean:
	rm -f snes-run
