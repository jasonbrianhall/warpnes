#include <sstream>
#include <vector>
#include <fstream>
#include <iostream>
#include <string>

#include "WarpNES.hpp"
#include "../UserData.hpp"
#include "Mappers.hpp"
#include "../Configuration.hpp"
#include "../Emulation/APU.hpp"
#include "../Emulation/PPU.hpp"

#ifdef ALLEGRO_BUILD
#include "../Emulation/Controller.hpp"
#else
#include "../Emulation/ControllerSDL.hpp"
#endif

#include "../Zapper.hpp"

// 6502 instruction cycle counts
const uint8_t WarpNES::instructionCycles[256] = {
    // 0x00-0x0F
    7, 6, 0, 8, 3, 3, 5, 5, 3, 2, 2, 2, 4, 4, 6, 6,
    // 0x10-0x1F
    2, 5, 0, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7,
    // 0x20-0x2F
    6, 6, 0, 8, 3, 3, 5, 5, 4, 2, 2, 2, 4, 4, 6, 6,
    // 0x30-0x3F
    2, 5, 0, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7,
    // 0x40-0x4F
    6, 6, 0, 8, 3, 3, 5, 5, 3, 2, 2, 2, 3, 4, 6, 6,
    // 0x50-0x5F
    2, 5, 0, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7,
    // 0x60-0x6F
    6, 6, 0, 8, 3, 3, 5, 5, 4, 2, 2, 2, 5, 4, 6, 6,
    // 0x70-0x7F
    2, 5, 0, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7,
    // 0x80-0x8F
    2, 6, 2, 6, 3, 3, 3, 3, 2, 2, 2, 2, 4, 4, 4, 4,
    // 0x90-0x9F
    2, 6, 0, 6, 4, 4, 4, 4, 2, 5, 2, 5, 5, 5, 5, 5,
    // 0xA0-0xAF
    2, 6, 2, 6, 3, 3, 3, 3, 2, 2, 2, 2, 4, 4, 4, 4,
    // 0xB0-0xBF
    2, 5, 0, 5, 4, 4, 4, 4, 2, 4, 2, 4, 4, 4, 4, 4,
    // 0xC0-0xCF
    2, 6, 2, 8, 3, 3, 5, 5, 2, 2, 2, 2, 4, 4, 6, 6,
    // 0xD0-0xDF
    2, 5, 0, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7,
    // 0xE0-0xEF
    2, 6, 2, 8, 3, 3, 5, 5, 2, 2, 2, 2, 4, 4, 6, 6,
    // 0xF0-0xFF
    2, 5, 0, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7};

WarpNES::WarpNES()
    : regA(0), regX(0), regY(0), regSP(0xFF), regPC(0), regP(0x24),
      totalCycles(0), frameCycles(0), prgROM(nullptr), chrROM(nullptr),
      prgSize(0), chrSize(0), romLoaded(false), masterCycles(0), ppuCycles(0),
      nmiPending(false), sram(nullptr), sramSize(0), sramEnabled(false),
      sramDirty(false) {
  // Initialize RAM
  memset(ram, 0, sizeof(ram));
  memset(&nesHeader, 0, sizeof(nesHeader));

  // Create components - they'll get CHR data when ROM is loaded
  apu = new APU();
  apu->setMemoryReader([this](uint16_t address) { return readByte(address); });
  ppu = new PPU(*this);

  controller1 = new Controller();
  controller2 = new Controller();

  zapper = new Zapper();
  zapperEnabled = 0;
  if (nesHeader.battery) {
    loadSRAM();
  }
    isNSF = false;
    nsf_init_addr = 0;
    nsf_play_addr = 0;
    nsf_total_songs = 0;
    nsf_current_song = 0;
    nsf_frame_counter = 0;
  
}

WarpNES::~WarpNES() {
  if (nesHeader.battery) {
    saveSRAM();
  }
  delete apu;
  delete ppu;

  delete controller1;
  delete controller2;

  delete zapper;
  unloadROM();
  cleanupSRAM();
}

void WarpNES::writeCNROMRegister(uint16_t address, uint8_t value) {
  uint8_t oldCHRBank = cnrom.chrBank;

  // Mapper 3: Write to $8000-$FFFF sets CHR bank
  cnrom.chrBank = value & 0x03; // Only 2 bits for CHR bank

  // Invalidate cache if CHR bank changed
  /*if (oldCHRBank != cnrom.chrBank) {
      ppu->invalidateTileCache();
  }*/
}

void WarpNES::writeCHRData(uint16_t address, uint8_t value) {
  if (address >= 0x2000)
    return;
  if (ext) {
    ext->chrWrite(address, value);
    return;
  }
  if (nesHeader.mapper == 119) {
    uint8_t raw = mmc3RawCHRBank(address >> 10);
    if (raw & 0x40) tqromChrRam[(raw & 7) * 0x400 + (address & 0x3FF)] = value;
    return;
  }

  // DON'T call catchUpPPU here - it causes infinite loops!
  // The cycle-accurate loop already keeps everything in sync

  // Handle CHR-RAM writes based on mapper type
  switch (nesHeader.mapper) {
  case 0: // NROM
    // NROM can have CHR-RAM if chrROMPages == 0
    if (nesHeader.chrROMPages == 0) {
      if (address < chrSize) {
        chrROM[address] = value; // chrROM is actually CHR-RAM

        static int nromChrWriteCount = 0;
        if (nromChrWriteCount < 5) {
          printf("NROM CHR-RAM write: $%04X = $%02X\n", address, value);
          nromChrWriteCount++;
        }
      }
    }
    // NROM with CHR-ROM: writes are ignored (read-only)
    break;

  case 1: // MMC1
    if (nesHeader.chrROMPages == 0) {
      // CHR-RAM is banked in 4 KB units like CHR-ROM
      uint32_t bank = (address < 0x1000) ? mmc1.currentCHRBank0 : mmc1.currentCHRBank1;
      chrROM[(bank * 0x1000 + (address & 0x0FFF)) % chrSize] = value;
    }
    // MMC1 with CHR-ROM: writes are ignored (banking controlled by registers)
    break;

  case 2: // UxROM
    // UxROM always uses CHR-RAM
    if (address < chrSize) {
      chrROM[address] = value; // chrROM is actually CHR-RAM for UxROM

      static int uxromChrWriteCount = 0;
      if (uxromChrWriteCount < 5) {
        printf("UxROM CHR-RAM write: $%04X = $%02X\n", address, value);
        uxromChrWriteCount++;
      }
    }
    break;

  case 3: // CNROM
    // CNROM typically uses CHR-ROM (read-only), but some variants have CHR-RAM
    if (nesHeader.chrROMPages == 0) {
      if (address < chrSize) {
        chrROM[address] = value;

        static int cnromChrWriteCount = 0;
        if (cnromChrWriteCount < 5) {
          printf("CNROM CHR-RAM write: $%04X = $%02X\n", address, value);
          cnromChrWriteCount++;
        }
      }
    }
    // CNROM with CHR-ROM: writes ignored
    break;

  case 4: // MMC3
  case 118:
  case 119:
    if (nesHeader.chrROMPages == 0) {
      // MMC3 with CHR-RAM, 1 KB banking
      if (address < 0x2000) {
        chrROM[(mmc3.currentCHRBanks[address >> 10] * 0x400 + (address & 0x3FF)) % chrSize] = value;

        static int mmc3ChrWriteCount = 0;
        if (mmc3ChrWriteCount < 5) {
          printf("MMC3 CHR-RAM write: $%04X = $%02X\n", address, value);
          mmc3ChrWriteCount++;
        }
      }
    }
    // MMC3 with CHR-ROM: writes ignored (banking controlled)
    break;

  case 66: // GxROM
    if (nesHeader.chrROMPages == 0) {
      // GxROM with CHR-RAM
      if (address < chrSize) {
        chrROM[address] = value;

        static int gxromChrWriteCount = 0;
        if (gxromChrWriteCount < 5) {
          printf("GxROM CHR-RAM write: $%04X = $%02X\n", address, value);
          gxromChrWriteCount++;
        }
      }
    }
    // GxROM with CHR-ROM: writes ignored
    break;

  case 40: // Mapper 40
    // Mapper 40 typically uses CHR-ROM (read-only)
    if (nesHeader.chrROMPages == 0) {
      if (address < chrSize) {
        chrROM[address] = value;

        static int mapper40ChrWriteCount = 0;
        if (mapper40ChrWriteCount < 5) {
          printf("Mapper 40 CHR-RAM write: $%04X = $%02X\n", address, value);
          mapper40ChrWriteCount++;
        }
      }
    }
    break;
  case 7: // AxROM
    // AxROM typically uses CHR-RAM
    if (address < chrSize) {
      chrROM[address] = value;

      static int axromChrWriteCount = 0;
      if (axromChrWriteCount < 5) {
        printf("AxROM CHR-RAM write: $%04X = $%02X\n", address, value);
        axromChrWriteCount++;
      }
    }
    break;

  case 9:  // MMC2
  case 10: // MMC4
    if (nesHeader.chrROMPages == 0) {
      if (address < chrSize) {
        chrROM[address] = value;

        static int mmc2_4ChrWriteCount = 0;
        if (mmc2_4ChrWriteCount < 5) {
          printf("MMC2/4 CHR-RAM write: $%04X = $%02X\n", address, value);
          mmc2_4ChrWriteCount++;
        }
      }
    }
    break;

  case 11: // Color Dreams
    if (nesHeader.chrROMPages == 0) {
      if (address < chrSize) {
        chrROM[address] = value;

        static int colorDreamsChrWriteCount = 0;
        if (colorDreamsChrWriteCount < 5) {
          printf("Color Dreams CHR-RAM write: $%04X = $%02X\n", address, value);
          colorDreamsChrWriteCount++;
        }
      }
    }
    break;

  case 13: // CPROM
    // CPROM uses CHR-RAM
    if (address < chrSize) {
      chrROM[address] = value;

      static int cpromChrWriteCount = 0;
      if (cpromChrWriteCount < 5) {
        printf("CPROM CHR-RAM write: $%04X = $%02X\n", address, value);
        cpromChrWriteCount++;
      }
    }
    break;

  case 28: // Action 53
  case 30: // UNROM 512
    // These modern homebrew mappers often use CHR-RAM
    if (address < chrSize) {
      chrROM[address] = value;

      static int homebrewChrWriteCount = 0;
      if (homebrewChrWriteCount < 5) {
        printf("Homebrew mapper %d CHR-RAM write: $%04X = $%02X\n",
               nesHeader.mapper, address, value);
        homebrewChrWriteCount++;
      }
    }
    break;

  default:
    // For unknown mappers, be safe and allow CHR-RAM writes if no CHR-ROM
    if (nesHeader.chrROMPages == 0) {
      if (address < chrSize) {
        chrROM[address] = value;

        static int unknownChrWriteCount = 0;
        if (unknownChrWriteCount < 3) {
          printf("Unknown mapper %d CHR-RAM write: $%04X = $%02X\n",
                 nesHeader.mapper, address, value);
          unknownChrWriteCount++;
        }
      }
    } else {
      // Unknown mapper with CHR-ROM - log the attempt but don't write
      static int unknownChrROMWriteCount = 0;
      if (unknownChrROMWriteCount < 3) {
        printf("Warning: Mapper %d attempted CHR-ROM write: $%04X = $%02X "
               "(ignored)\n",
               nesHeader.mapper, address, value);
        unknownChrROMWriteCount++;
      }
    }
    break;
  }
}

// Modify loadROM to initialize SRAM:
bool WarpNES::loadROM(const std::string &filename) {
  prgMapGen++;
  std::ifstream file(filename, std::ios::binary);
  if (!file.is_open()) {
    std::cerr << "Failed to open ROM file: " << filename << std::endl;
    return false;
  }

  // Extract base filename for save files
  size_t lastSlash = filename.find_last_of("/\\");
  size_t lastDot = filename.find_last_of('.');
  if (lastSlash == std::string::npos)
    lastSlash = 0;
  else
    lastSlash++;
  if (lastDot == std::string::npos || lastDot < lastSlash)
    lastDot = filename.length();

  romBaseName = filename.substr(lastSlash, lastDot - lastSlash);

  // Parse NES header
  if (!parseNESHeader(file)) {
    std::cerr << "Invalid NES ROM header" << std::endl;
    return false;
  }

  // Skip trainer if present
  if (nesHeader.trainer) {
    file.seekg(512, std::ios::cur);
  }

  // Load PRG ROM
  if (!loadPRGROM(file)) {
    std::cerr << "Failed to load PRG ROM" << std::endl;
    return false;
  }

  // Load CHR ROM
  if (!loadCHRROM(file)) {
    std::cerr << "Failed to load CHR ROM" << std::endl;
    return false;
  }

  file.close();
  romLoaded = true;

  std::cout << "ROM loaded successfully: " << filename << std::endl;
  std::cout << "PRG ROM: " << (prgSize / 1024)
            << "KB, CHR ROM: " << (chrSize / 1024) << "KB" << std::endl;
  std::cout << "Mapper: " << (int)nesHeader.mapper << ", Mirroring: "
            << (nesHeader.mirroring ? "Vertical" : "Horizontal") << std::endl;

  // Initialize SRAM for battery games
  initializeSRAM();

  // Reset emulator state
  reset();

  return true;
}

void WarpNES::unloadROM() {
  if (prgROM) {
    delete[] prgROM;
    prgROM = nullptr;
  }
  if (chrROM) {
    delete[] chrROM;
    chrROM = nullptr;
  }
  prgSize = chrSize = 0;
  delete ext;
  ext = nullptr;
  romLoaded = false;
}

bool WarpNES::parseNESHeader(std::ifstream &file) {
  uint8_t header[16];
  file.read(reinterpret_cast<char *>(header), 16);

  if (!file.good())
    return false;

  // Check "NES\x1A" signature
  if (header[0] != 'N' || header[1] != 'E' || header[2] != 'S' ||
      header[3] != 0x1A) {
    std::cout << "Invalid NES signature" << std::endl;
    return false;
  }

  // Detect iNES format version
  bool isINES2 = false;
  if ((header[7] & 0x0C) == 0x08) {
    isINES2 = true;
    std::cout << "ROM Format: iNES 2.0" << std::endl;
  } else if ((header[7] & 0x0C) == 0x00) {
    // Check if bytes 12-15 are zero (archaic iNES vs iNES 1.0)
    bool hasTrailingZeros = (header[12] == 0 && header[13] == 0 &&
                             header[14] == 0 && header[15] == 0);
    if (hasTrailingZeros) {
      std::cout << "ROM Format: iNES 1.0" << std::endl;
    } else {
      std::cout << "ROM Format: Archaic iNES" << std::endl;
    }
  } else {
    // Junk in byte 7 (e.g. "DiskDude!" headers from old dumping tools).
    // Other emulators ignore bytes 7-15 here, so treat it as archaic iNES;
    // the mapper parse below falls back to header[6] only.
    std::cout << "ROM Format: Archaic iNES (junk in header bytes 7-15)" << std::endl;
  }

  // Parse basic header info
  nesHeader.prgROMPages = header[4];
  nesHeader.chrROMPages = header[5];

  // Parse mapper number
  if (isINES2) {
    // iNES 2.0 mapper parsing (12-bit mapper number)
    nesHeader.mapper =
        (header[6] >> 4) | (header[7] & 0xF0) | ((header[8] & 0x0F) << 8);
  } else {
    // iNES 1.0 mapper parsing (8-bit mapper number)
    nesHeader.mapper = (header[6] >> 4) | (header[7] & 0xF0);
    // Archaic headers ("DiskDude!" etc.) have junk in bytes 7-15
    if (header[12] || header[13] || header[14] || header[15])
      nesHeader.mapper = header[6] >> 4;
  }
  nesHeader.submapper = isINES2 ? (header[8] >> 4) : 0;
  nesHeader.isNES2 = isINES2;
  nesHeader.fourScreen = (header[6] & 0x08) != 0;
  nesHeader.chrRamSize = 0;
  if (isINES2 && (header[11] & 0x0F)) nesHeader.chrRamSize = 64u << (header[11] & 0x0F);
  nesHeader.expansionDevice = isINES2 ? (header[15] & 0x3F) : 0;
  if (nesHeader.mapper == 155) nesHeader.mapper = 1;  // MMC1A: same as MMC1 here

  nesHeader.mirroring = header[6] & 0x01;
  nesHeader.battery = (header[6] & 0x02) != 0;
  nesHeader.trainer = (header[6] & 0x04) != 0;

  // Print detailed header info
  std::cout << "=== ROM Header Info ===" << std::endl;
  std::cout << "PRG ROM Pages: " << (int)nesHeader.prgROMPages << " (16KB each)"
            << std::endl;
  std::cout << "CHR ROM Pages: " << (int)nesHeader.chrROMPages << " (8KB each)"
            << std::endl;
  std::cout << "Mapper: " << (int)nesHeader.mapper << std::endl;
  std::cout << "Mirroring: "
            << (nesHeader.mirroring ? "Vertical" : "Horizontal") << std::endl;
  std::cout << "Battery: " << (nesHeader.battery ? "Yes" : "No") << std::endl;
  std::cout << "Trainer: " << (nesHeader.trainer ? "Yes" : "No") << std::endl;

  // Check for unsupported features
  static const int builtIn[] = {0, 1, 2, 3, 4, 5, 7, 9, 10, 40, 66, 118, 119};
  bool supported = mapperImplemented(nesHeader.mapper);
  for (int m : builtIn) if (m == nesHeader.mapper) supported = true;
  if (!supported) {
    std::cout << "WARNING: Mapper " << (int)nesHeader.mapper << " not supported"
              << std::endl;
  }

  // Mapper-specific notes
  switch (nesHeader.mapper) {
  case 0:
    std::cout << "Mapper: NROM (simple)" << std::endl;
    break;
  case 1:
    std::cout << "Mapper: MMC1 (complex)" << std::endl;
    break;
  case 2:
    std::cout << "Mapper: UxROM (Contra, Mega Man, Duck Tales)" << std::endl;
    break;
  case 3:
    std::cout << "Mapper: CNROM (simple CHR banking)" << std::endl;
    break;
  case 4:
    std::cout << "Mapper: MMC3 (complex)" << std::endl;
    break;
  case 40:
    std::cout << "Mapper: ROM Hack for SMB lost levels" << std::endl;
    break;
  case 66:
    std::cout << "Mapper: GxROM" << std::endl;
    break;
  default:
    std::cout << "Mapper: " << (int)nesHeader.mapper
              << std::endl;
    break;
  }

  if (isINES2) {
    std::cout << "WARNING: iNES 2.0 features not fully implemented"
              << std::endl;
  }

  return true;
}

bool WarpNES::loadPRGROM(std::ifstream &file) {
  prgSize = nesHeader.prgROMPages * 16384; // 16KB pages
  if (prgSize == 0)
    return false;

  prgROM = new uint8_t[prgSize];
  file.read(reinterpret_cast<char *>(prgROM), prgSize);

  // Some bad headers claim more PRG than the file holds; mirror what we got.
  std::streamsize got = file.gcount();
  if (got < (std::streamsize)prgSize) {
    if (got < 0x4000) return false;
    std::cout << "WARNING: header claims " << prgSize << " bytes PRG, file has "
              << got << "; mirroring" << std::endl;
    for (uint32_t i = got; i < prgSize; i++) prgROM[i] = prgROM[i % got];
    file.clear();
  }
  return true;
}

bool WarpNES::loadCHRROM(std::ifstream &file) {
  printf("LoadCHRROM\n");
  chrSize = nesHeader.chrROMPages * 8192; // 8KB pages
  if (chrSize == 0) {
    chrSize = nesHeader.chrRamSize >= 8192 ? nesHeader.chrRamSize : mapperChrRamSize(nesHeader.mapper);
    chrROM = new uint8_t[chrSize];
    memset(chrROM, 0, chrSize);

    // METROID FIX: Initialize tile 255 as a proper blank tile
    if (nesHeader.mapper == 1) {
      // Tile 255 starts at address 255 * 16 = 0x1FF0
      // Set it to all zeros (which is palette index 0 = transparent)
      // This is already done by memset, but let's be explicit
      for (int i = 0; i < 16; i++) {
        chrROM[0x1FF0 + i] = 0x00;
      }
      printf("Initialized CHR-RAM tile 255 as blank for Metroid\n");
    }

    printf("Using CHR RAM (8KB) for mapper %d\n", nesHeader.mapper);
    return true;
  }

  printf("LoadCHRROM2\n");
  chrROM = new uint8_t[chrSize];
  file.read(reinterpret_cast<char *>(chrROM), chrSize);

  printf("Loaded CHR ROM: %d bytes for mapper %d\n", chrSize, nesHeader.mapper);

  uint32_t totalCHRBanks = chrSize / 0x400;
  printf("=== CHR ROM DEBUG ===\n");
  printf("CHR ROM Size: %d bytes (%d KB)\n", chrSize, chrSize / 1024);
  printf("Total 1KB CHR banks: %d (0x00 - 0x%02X)\n", totalCHRBanks,
         totalCHRBanks - 1);
  printf("CHR ROM Pages: %d\n", nesHeader.chrROMPages);

  printf("Bank validity check:\n");
  for (int bank : {0x00, 0x08, 0x09, 0x0C, 0x10, 0x11, 0x18, 0x19}) {
    bool valid = (bank < totalCHRBanks);
    printf("  Bank 0x%02X: %s\n", bank, valid ? "VALID" : "OUT OF BOUNDS!");
  }
  printf("=== END CHR DEBUG ===\n");

  return file.good();
}

void WarpNES::handleNMI() {
  static int nmiCount = 0;

  nmiCount++;

  // Push PC and status to stack
  pushWord(regPC);
  pushByte(regP & ~FLAG_BREAK);
  setFlag(FLAG_INTERRUPT, true);

  // Jump to NMI vector
  regPC = readWord(0xFFFA);

  totalCycles += 7;
  frameCycles += 7;
}

void WarpNES::update() {
    if (!romLoaded) return;

    applyCheatPokes();
    updateCycleAccurate();
}

void WarpNES::setCheatPokes(const CheatPoke* list, int count) {
    if (count < 0) count = 0;
    if (count > MAX_CHEAT_POKES) count = MAX_CHEAT_POKES;
    // Hide the list while it changes, so a frame running on another thread
    // sees either nothing or the new list, never a half-written entry
    cheatReadHooks.store(0);
    cheatPokeCount.store(0);
    int hooks = 0;
    for (int i = 0; i < count; i++) {
        cheatPokes[i] = list[i];
        if (list[i].address >= 0x2000) hooks++;
    }
    cheatPokeCount.store(count);
    cheatReadHooks.store(hooks);
}

void WarpNES::applyCheatPokes() {
    int n = cheatPokeCount.load();
    for (int i = 0; i < n; i++) {
        const CheatPoke& c = cheatPokes[i];
        if (c.address >= 0x2000) continue;   // read hook
        uint8_t& cell = ram[c.address & 0x7FF];
        if (!c.useCompare || cell == c.compare) cell = c.value;
    }
}

uint8_t WarpNES::cheatRead(uint16_t address, uint8_t data) {
    int n = cheatPokeCount.load(std::memory_order_relaxed);
    for (int i = 0; i < n; i++) {
        const CheatPoke& c = cheatPokes[i];
        if (c.address == address && (!c.useCompare || data == c.compare)) return c.value;
    }
    return data;
}

void WarpNES::callNSFPlayRoutine() {
    if (!isNSF) return;
    
    // Save current CPU state
    uint8_t saved_A = regA;
    uint8_t saved_X = regX;
    uint8_t saved_Y = regY;
    uint8_t saved_P = regP;
    uint16_t saved_PC = regPC;
    uint8_t saved_SP = regSP;
    
    // Set up for play routine call - use JSR simulation
    regSP = 0xFF;  // Reset stack
    regPC = nsf_play_addr;
    
    // Simulate JSR by pushing return address
    regSP--;
    prgROM[0x0100 + regSP] = 0xFF;  // High byte of return address
    regSP--;
    prgROM[0x0100 + regSP] = 0xFF;  // Low byte of return address
    
    // Execute play routine until RTS
    int max_cycles = 10000;
    while (max_cycles-- > 0) {
        uint8_t opcode = readByte(regPC);
        
        if (opcode == 0x60) {  // RTS instruction
            // Pull return address from stack
            regSP++;
            uint8_t pcl = prgROM[0x0100 + regSP];
            regSP++;
            uint8_t pch = prgROM[0x0100 + regSP];
            uint16_t return_addr = pcl | (pch << 8);
            
            if (return_addr == 0xFFFF) {
                break;  // Our special return address
            }
            regPC = return_addr + 1;  // RTS adds 1
        } else {
            executeInstruction();
        }
    }
    
    // Restore CPU state
    regA = saved_A;
    regX = saved_X;
    regY = saved_Y;
    regP = saved_P;
    regPC = saved_PC;
    regSP = saved_SP;
}

bool WarpNES::loadNSF(const char* filename) {
    FILE* file = fopen(filename, "rb");
    if (!file) {
        return false;
    }
    
    // Read NSF header
    struct NSFHeader {
        char magic[5];
        uint8_t version;
        uint8_t total_songs;
        uint8_t starting_song;
        uint16_t load_addr;
        uint16_t init_addr;
        uint16_t play_addr;
        char title[32];
        char artist[32];
        char copyright[32];
        uint16_t ntsc_speed;
        uint8_t bankswitch[8];
        uint16_t pal_speed;
        uint8_t pal_ntsc_bits;
        uint8_t extra_sound;
        uint8_t expansion[4];
    } header;
    
    if (fread(&header, sizeof(header), 1, file) != 1) {
        fclose(file);
        return false;
    }
    
    if (strncmp(header.magic, "NESM\x1A", 5) != 0) {
        fclose(file);
        return false;
    }
    
    // Clear memory
    memset(ram, 0, sizeof(ram));
    
    // Allocate standard NES ROM space
    if (prgROM) {
        delete[] prgROM;
    }
    prgSize = 0x8000; // 32KB
    prgROM = new uint8_t[prgSize];
    memset(prgROM, 0, prgSize);
    
    // Read NSF data
    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    long rom_size = file_size - sizeof(header);
    
    if (rom_size > 0) {
        fseek(file, sizeof(header), SEEK_SET);
        uint8_t* rom_data = new uint8_t[rom_size];
        fread(rom_data, 1, rom_size, file);
        
        // Load NSF data into ROM starting from load_addr
        uint16_t load_addr = header.load_addr;
        for (long i = 0; i < rom_size; i++) {
            uint16_t addr = load_addr + i;
            if (addr >= 0x8000 && addr < 0x10000) {
                uint32_t rom_offset = addr - 0x8000;
                if (rom_offset < prgSize) {
                    prgROM[rom_offset] = rom_data[i];
                }
            } else if (addr < 0x2000) {
                ram[addr & 0x7FF] = rom_data[i];
            }
        }
        
        // Create interrupt vectors pointing to NSF routines
        // Reset vector points to init routine
        prgROM[0x7FFC] = header.init_addr & 0xFF;
        prgROM[0x7FFD] = (header.init_addr >> 8) & 0xFF;
        
        // IRQ vector points to play routine  
        prgROM[0x7FFE] = header.play_addr & 0xFF;
        prgROM[0x7FFF] = (header.play_addr >> 8) & 0xFF;
        
        delete[] rom_data;
    }
    
    fclose(file);
    
    // Set up as regular NES ROM
    isNSF = true;
    nsf_init_addr = header.init_addr;
    nsf_play_addr = header.play_addr;
    nsf_total_songs = header.total_songs;
    nsf_current_song = header.starting_song;
    
    // Standard NES header setup
    nesHeader.mapper = 0;
    nesHeader.chrROMPages = 0;
    nesHeader.prgROMPages = 2; // 32KB
    nesHeader.battery = false;
    nesHeader.trainer = false;
    nesHeader.mirroring = 0;
    
    romLoaded = true;
    
    // Use normal reset
    reset();
    
    // Initialize song using standard CPU execution
    regA = nsf_current_song - 1;
    regX = 0; // NTSC
    regY = 0;
    regPC = nsf_init_addr;
    
    return true;
}

void WarpNES::initNSFSong(uint8_t song_number) {
    if (!isNSF) return;
    
    nsf_current_song = song_number;
    nsf_frame_counter = 0;
    
    // Save current CPU state
    uint8_t saved_A = regA;
    uint8_t saved_X = regX;
    uint8_t saved_Y = regY;
    uint8_t saved_P = regP;
    uint16_t saved_PC = regPC;
    uint8_t saved_SP = regSP;
    
    // Set up CPU state for NSF init call
    regA = song_number - 1;  // 0-based song number
    regX = 0;                // NTSC flag
    regY = 0;
    regSP = 0xFF;
    regP = 0x24;             // Standard processor status
    regPC = nsf_init_addr;
    
    // Push a return address onto the stack
    pushWord(0xFFFF);  // Special return address
    
    // Execute init routine until we hit our return address
    int max_cycles = 100000;
    while (regPC != 0xFFFF && max_cycles-- > 0) {
        executeInstruction();
    }
    
    // Restore CPU state
    regA = saved_A;
    regX = saved_X;
    regY = saved_Y;
    regP = saved_P;
    regPC = saved_PC;
    regSP = saved_SP;
    
    printf("NSF: Initialized song %d\n", song_number);
}

void WarpNES::updateFrameBased() {
  if (!romLoaded)
    return;
  static int frameCount = 0;
  frameCycles = 0;

  // More precise NTSC timing
  const int CYCLES_PER_SCANLINE = 113;
  const int VISIBLE_SCANLINES = 240;
  const int VBLANK_START_SCANLINE = 241;
  const int TOTAL_SCANLINES = 262;

  // Execute visible scanlines (0-240)
  for (int scanline = 0; scanline <= VISIBLE_SCANLINES; scanline++) {
    for (int cycle = 0; cycle < CYCLES_PER_SCANLINE; cycle++) {
      executeInstruction();
    }

    // Simulate sprite 0 hit around scanline 32 (status bar area)
    if (scanline == 32 && (ppu->getMask() & 0x18)) { // If rendering enabled
      ppu->setSprite0Hit(true);
    }
  }

  // CAPTURE SCROLL VALUE RIGHT BEFORE VBLANK
  ppu->captureFrameScroll();

  // Start VBlank on scanline 241
  ppu->setVBlankFlag(true);

  // Execute a few cycles to let the game see VBlank before NMI
  for (int i = 0; i < 3; i++) {
    executeInstruction();
  }

  // Trigger NMI if enabled
  if (ppu->getControl() & 0x80) {
    handleNMI();
  }

  // Execute remaining VBlank scanlines (241-261)
  for (int scanline = VBLANK_START_SCANLINE; scanline < TOTAL_SCANLINES;
       scanline++) {
    for (int cycle = 0; cycle < CYCLES_PER_SCANLINE; cycle++) {
      executeInstruction();
    }
  }

  // Clear VBlank flag and sprite 0 hit at start of next frame
  ppu->setVBlankFlag(false);
  ppu->setSprite0Hit(false);

  frameCount++;

  // Advance audio frame
  if (Configuration::getAudioEnabled()) {
    apu->stepFrame();
  }
}

void WarpNES::updateCycleAccurate() {
  if (!romLoaded)
    return;

  static int debugFrame = 0;
  frameCycles = 0;
  ppuCycleState.scanline = 0;
  ppuCycleState.cycle = 0;
  ppuCycleState.inVBlank = false;
  ppuCycleState.renderingEnabled = false;

  // NTSC PPU timing constants
  const int CYCLES_PER_SCANLINE = 341;
  const int VISIBLE_SCANLINES = 240;
  const int VBLANK_START_SCANLINE = 241;
  const int TOTAL_SCANLINES = 262;
  const int CPU_DIVIDER = 3; // CPU runs every 3 PPU cycles

  // Frame timing state
  bool frameEven =
      (totalCycles / (TOTAL_SCANLINES * CYCLES_PER_SCANLINE / CPU_DIVIDER)) %
          2 ==
      0;

  // The mapper can't change during a frame; look these up once
  const int mapperNum = nesHeader.mapper;
  const bool mmc3Family = isMMC3Family();

  for (int scanline = 0; scanline < TOTAL_SCANLINES; scanline++) {
    ppuCycleState.scanline = scanline;

    // Determine scanline state
    if (scanline < VISIBLE_SCANLINES) {
      ppuCycleState.inVBlank = false;
      ppuCycleState.renderingEnabled = (ppu->getMask() & 0x18) != 0;
    } else if (scanline == VBLANK_START_SCANLINE) {
      ppuCycleState.inVBlank = true;
    } else if (scanline == 261) {
      ppuCycleState.inVBlank = false;
      ppuCycleState.renderingEnabled = (ppu->getMask() & 0x18) != 0;
    }

    // Calculate cycles for this scanline
    int cyclesThisScanline = CYCLES_PER_SCANLINE;
    if (scanline == 261 && frameEven && ppuCycleState.renderingEnabled) {
      cyclesThisScanline = 340; // Skip cycle 340 on odd frames when rendering
    }

    // One CPU instruction (with any pending mapper IRQ taken first).
    auto runCPU = [&]() {
      // Low 32 bits are enough for the few cycles one instruction takes,
      // and cheaper than 64-bit arithmetic on 32-bit CPUs (DOS)
      uint32_t cyclesBefore = (uint32_t)totalCycles;
      // Mapper IRQ line (level-triggered): taken between instructions
      // whenever it is asserted and the I flag is clear.
      bool mapperIRQ = (mmc3Family && mmc3.irqPending) ||
                       (mapperNum == 5 && mmc5.irqPending && mmc5.irqEnable) ||
                       (ext && ext->irq);
      if (mapperIRQ && !getFlag(FLAG_INTERRUPT)) {
        pushWord(regPC);
        pushByte((regP & ~FLAG_BREAK) | 0x20);
        setFlag(FLAG_INTERRUPT, true);
        regPC = readWord(0xFFFE);
        totalCycles += 7;
        frameCycles += 7;
      }
      executeInstruction();
      uint32_t cyclesUsed = (uint32_t)totalCycles - cyclesBefore;
      cpuCycleDebt -= (int)(cyclesUsed * CPU_DIVIDER);
      if (ext && ext->wantsCpuClock) ext->cpuClock((int)cyclesUsed);

      masterCycles = totalCycles;
    };
    const bool countsPPUCycles = (scanline == 240 || scanline == 261);

    // Dots where the PPU or mapper acts get the full treatment below; on
    // every other dot the only thing that can happen is a CPU instruction.
    // So: find the next such event dot, run the CPU instructions due before
    // it back to back, then process the event dot. cpuCycleDebt is the
    // PPU-cycle budget available to the CPU: each dot adds one, each
    // instruction spends 3 per CPU cycle it took (including DMA stalls); it
    // may go negative, which makes the CPU wait for the PPU to catch up.
    // Checked against the dot-by-dot loop with frame hashes.
    int cycle = 0;
    while (cycle < cyclesThisScanline) {
      int evt = cycle <= 1 ? cycle : cycle <= 256 ? 256 : cycle <= 257 ? 257
              : cycle <= 280 ? 280 : cyclesThisScanline;
      int s0 = ppu->sprite0EventDot();
      if (s0 >= cycle && s0 < evt) evt = s0;
      if (mmc3Family || (ext && ext->wantsScanline)) {
        if (cycle <= 260 && 260 < evt) evt = 260;
        else if (mmc3Family && cycle <= 324 && 324 < evt) evt = 324;
      }
      if (mapperNum == 5 && cycle <= 337 && 337 < evt) evt = 337;
      if (scanline == VBLANK_START_SCANLINE && cycle <= 1) evt = cycle;
      if (evt > cyclesThisScanline) evt = cyclesThisScanline;

      // CPU instructions on the quiet dots before the event
      for (;;) {
        int fire = cycle + (CPU_DIVIDER - 1 - cpuCycleDebt);  // dot it runs on
        if (fire < cycle) fire = cycle;
        if (fire >= evt) break;
        int skipped = fire - cycle;
        cpuCycleDebt += skipped + 1;  // the quiet dots, plus this one
        if (countsPPUCycles) ppu->addCycles(skipped);
        ppuCycleState.cycle = fire;
        ppu->stepCycleFast(scanline, fire, mapperNum);  // position only
        runCPU();
        cycle = fire + 1;
      }

      // Quiet dots up to the event (or the end of the line)
      int skipped = evt - cycle;
      if (skipped > 0) {
        cpuCycleDebt += skipped;
        if (countsPPUCycles) ppu->addCycles(skipped);
        cycle = evt;
      }
      if (cycle >= cyclesThisScanline) break;

      ppuCycleState.cycle = cycle;

      // VBlank flag set on cycle 1 of scanline 241
      if (scanline == VBLANK_START_SCANLINE && cycle == 1) {
        ppu->captureFrameScroll();

        // Fire NMI immediately if enabled
        if (ppu->getControl() & 0x80) {
          handleNMI();
          cpuCycleDebt -= 7 * CPU_DIVIDER; // NMI entry takes 7 CPU cycles
        }
      }

      // Sprite 0 hit is detected pixel-accurately inside PPU::stepCycle

      // Step PPU cycle
      ppu->stepCycleFast(scanline, cycle, mapperNum);

      if (mmc3Family) {
        // checkMMC3IRQ only acts on dot 260 or 324
        if (cycle == 260 || cycle == 324) checkMMC3IRQ(scanline, cycle);
      } else if (mapperNum == 5) {
        stepMMC5Scanline(scanline, cycle);
      } else if (ext && ext->wantsScanline && cycle == 260 &&
                 (scanline < 240 || scanline == 261) && (ppu->getMask() & 0x18)) {
        ext->scanline();
      }

      cpuCycleDebt++;
      if (cpuCycleDebt >= CPU_DIVIDER) runCPU();
      cycle++;
    }
  }

  // End of frame cleanup
  ppu->setVBlankFlag(false);
  ppu->setSprite0Hit(false);

  // Bring audio up to the end of this frame
  syncAPU();
}

// Run the APU up to the current CPU cycle. Called before every APU register
// access so writes land at the right point in the audio stream.
void WarpNES::syncAPU() {
  if (totalCycles < apuCycle) {
    apuCycle = totalCycles;  // counter was reset (reset / state load)
  }
  uint64_t delta = totalCycles - apuCycle;
  apuCycle = totalCycles;
  if (delta > 120000) delta = 120000;  // don't burst after a jump in time
  apu->run((uint32_t)delta);
}

bool WarpNES::isPixelBright(uint16_t pixelColor) {
  // Convert 16-bit color to RGB components
  // Assuming 5-6-5 RGB format (adjust based on your actual format)
  uint8_t r = (pixelColor >> 11) & 0x1F;
  uint8_t g = (pixelColor >> 5) & 0x3F;
  uint8_t b = pixelColor & 0x1F;

  // Scale to 8-bit values
  r = (r * 255) / 31;
  g = (g * 255) / 63;
  b = (b * 255) / 31;

  // Calculate brightness (simple luminance formula)
  int brightness = (r * 299 + g * 587 + b * 114) / 1000;

  // Duck Hunt typically detects white/light colors (brightness > 200)
  return brightness > 200;
}

void WarpNES::checkSprite0Hit(int scanline, int cycle) {
  if (ppu->getStatus() & 0x40)
    return; // Already hit
  if (!ppuCycleState.renderingEnabled)
    return; // Rendering disabled
  if (scanline >= 240)
    return; // Not visible scanline

  uint8_t sprite0_y = ppu->getOAM()[0];
  uint8_t sprite0_x = ppu->getOAM()[3];

  sprite0_y++; // Sprite delay

  int spriteHeight = (ppu->getControl() & 0x20) ? 16 : 8;

  // Simple collision detection - if we're in sprite 0's area
  if (scanline >= sprite0_y && scanline < sprite0_y + spriteHeight) {
    if (cycle >= sprite0_x && cycle < sprite0_x + 8) {
      // WE GOT A HIT!
      ppu->setSprite0Hit(true);
      // printf("*** SPRITE 0 HIT DETECTED *** at scanline %d, cycle %d (sprite
      // at x=%d, y=%d)\n",  scanline, cycle, sprite0_x, sprite0_y-1);
    }
  }
}

void WarpNES::reset() {
  prgMapGen++;
  if (!romLoaded)
    return;

  // Reset CPU state
  regA = regX = regY = 0;
  regSP = 0xFF;
  regP = 0x24;
  totalCycles = frameCycles = 0;
  cpuCycleDebt = 0;
  createExtMapper();
  if (nesHeader.mapper == 1) {
    // Reset MMC1 state properly
    mmc1 = MMC1State(); // Reset to default constructor state

    mmc1.control = 0x0C; // Mode 3: 16KB PRG mode, last bank fixed at $C000
    mmc1.shiftRegister = 0x10;
    mmc1.shiftCount = 0;
    mmc1.prgBank = 0;
    mmc1.chrBank0 = 0;
    mmc1.chrBank1 = 0;

    updateMMC1Banks();
  } else if (nesHeader.mapper == 66) {
    gxrom = GxROMState();
  } else if (nesHeader.mapper == 7) {
    axromReg = 0;
  } else if (nesHeader.mapper == 2) {
    uxrom = UxROMState();
  } else if (nesHeader.mapper == 3) {
    cnrom = CNROMState();
  } else if (isMMC3Family()) {
    mmc3 = MMC3State();
    memset(tqromChrRam, 0, sizeof(tqromChrRam));
    mmc5 = MMC5State();
    mmc3.bankData[0] = 0;
    mmc3.bankData[1] = 2;
    mmc3.bankData[2] = 4;
    mmc3.bankData[3] = 5;
    mmc3.bankData[4] = 6;
    mmc3.bankData[5] = 7;
    mmc3.bankData[6] = 0; // First PRG bank
    mmc3.bankData[7] = 1; // Second PRG bank
    mmc3.bankSelect = 0;
    mmc3.irqPending = false;
    mmc3.irqEnable = false;
    updateMMC3Banks();
  } else if (isMMC2Family()) {
    mmc2 = MMC2State();
    updateMMC2Banks();
  } else if (nesHeader.mapper == 40) {
    mapper40 = Mapper40State();
    mapper40.prgBank = 0;          // Start with bank 0 at $8000
    mapper40.irqCounter = 0;       // Counter starts at 0
    mapper40.irqEnable = false;    // IRQ disabled at startup
    mapper40.irqPending = false;   // No pending IRQ
        
    printf("Mapper 40: Reset - PRG bank 0, IRQ disabled\n");
  }
  // NOW read reset vector from correct location
  uint8_t lowByte = readByte(0xFFFC);
  uint8_t highByte = readByte(0xFFFD);
  regPC = lowByte | (highByte << 8);

  // Clear RAM
  memset(ram, 0, sizeof(ram));
}

void WarpNES::createExtMapper() {
  delete ext;
  ext = nullptr;
  // Drop any cached PRG slots: readByte() trusts a valid slot without
  // checking for ext / MMC5, whose reads never fill the cache
  for (int s = 0; s < 4; s++) prgSlotPtr[s] = nullptr;
  prgMapGen++;
  MapperInfo info;
  info.number = nesHeader.mapper;
  info.submapper = nesHeader.submapper;
  info.prg = prgROM;
  info.prgSize = prgSize;
  info.chr = chrROM;
  info.chrSize = chrSize;
  info.chrRam = (nesHeader.chrROMPages == 0);
  info.verticalMirroring = nesHeader.mirroring != 0;
  info.fourScreen = nesHeader.fourScreen;
  info.battery = nesHeader.battery;
  info.wram = sram;
  info.wramSize = sramSize;
  ext = createMapper(info);
  if (apu) {
    if (ext && ext->hasAudio) {
      Mapper* m = ext;
      apu->setExpansionAudio([m](uint32_t n) { return m->audio(n); });
    } else {
      apu->setExpansionAudio(nullptr);
    }
  }
}

void WarpNES::checkCHRLatch(uint16_t address, uint8_t tileID) {
  if (isMMC2Family()) {
    checkMMC2CHRLatch(address, tileID);
  }
}

void WarpNES::step() {
  if (!romLoaded)
    return;
  executeInstruction();
}

void WarpNES::stepPPUCycle() {
  int scanline = ppuCycleState.scanline;
  int cycle = ppuCycleState.cycle;

  // Background fetching during visible scanlines and pre-render
  if ((scanline < 240 || scanline == 261) && ppuCycleState.renderingEnabled) {

    // Tile fetching happens on specific cycles
    int fetchCycle = cycle % 8;

    switch (fetchCycle) {
    case 1: // Fetch nametable byte
      if (cycle >= 1 && cycle <= 256) {
        // This is where CHR bank switches can affect fetching
        stepPPUFetchNametable();
      }
      break;

    case 3: // Fetch attribute byte
      if (cycle >= 1 && cycle <= 256) {
        stepPPUFetchAttribute();
      }
      break;

    case 5: // Fetch pattern table low byte
      if (cycle >= 1 && cycle <= 256) {
        stepPPUFetchPatternLow();
      }
      break;

    case 7: // Fetch pattern table high byte
      if (cycle >= 1 && cycle <= 256) {
        stepPPUFetchPatternHigh();
      }
      break;
    }

    // Sprite evaluation (cycles 65-256)
    if (cycle >= 65 && cycle <= 256) {
      stepPPUSpriteEvaluation();
    }
  }
}

void WarpNES::stepPPUFetchNametable() {
  // Nametable fetch - doesn't usually affect mappers
  // But MMC3 A12 line changes can happen here
  if (nesHeader.mapper == 4) {
    // Check for A12 transitions during nametable access
    stepMMC3A12Transition(false); // Nametable access
  }
}

void WarpNES::stepPPUFetchAttribute() {
  // Attribute fetch - similar to nametable
  if (nesHeader.mapper == 4) {
    stepMMC3A12Transition(false);
  }
}

void WarpNES::stepPPUFetchPatternLow() {
  // Pattern table fetch - this is where CHR banking matters!
  if (nesHeader.mapper == 4) {
    stepMMC3A12Transition(true); // Pattern table access (A12 high)
  }

  // For other mappers, CHR data is fetched here
  // This is where CHR-RAM updates would be visible
}

void WarpNES::stepPPUFetchPatternHigh() {
  // Second pattern table fetch
  if (nesHeader.mapper == 4) {
    stepMMC3A12Transition(true);
  }
}

void WarpNES::stepPPUSpriteEvaluation() {
  // Sprite evaluation logic
  // This affects sprite 0 hit detection
}

void WarpNES::stepPPUEndOfScanline(int scanline) {
  // End-of-scanline events
  // Scroll register updates, etc.
}

void WarpNES::executeInstruction() {

  uint8_t opcode = fetchByte();
  uint8_t cycles = instructionCycles[opcode];
  extraCycles = 0;
  pageCrossed = false;
  // Register writes happen on the instruction's last cycle; tell the PPU how
  // many dots after "now" that is so mid-scanline writes land precisely.
  ppu->setWriteDotOffset(cycles > 0 ? (cycles - 1) * 3 : 0);

  //printf("Opcode %i\n", opcode);

#ifdef PRINTOPCODE
  if (opcode == 0x02 || opcode == 0x03 || opcode == 0x04 || opcode == 0x07 ||
      opcode == 0x0B || opcode == 0x0C || opcode == 0x0F || opcode == 0x12 ||
      opcode == 0x13 || opcode == 0x14 || opcode == 0x17 || opcode == 0x1A ||
      opcode == 0x1B || opcode == 0x1C || opcode == 0x1F || opcode == 0x22 ||
      opcode == 0x23 || opcode == 0x27 || opcode == 0x2B || opcode == 0x2F ||
      opcode == 0x32 || opcode == 0x33 || opcode == 0x34 || opcode == 0x37 ||
      opcode == 0x3A || opcode == 0x3B || opcode == 0x3C || opcode == 0x3F ||
      opcode == 0x42 || opcode == 0x43 || opcode == 0x44 || opcode == 0x47 ||
      opcode == 0x4B || opcode == 0x4F || opcode == 0x52 || opcode == 0x53 ||
      opcode == 0x54 || opcode == 0x57 || opcode == 0x5A || opcode == 0x5B ||
      opcode == 0x5C || opcode == 0x5F || opcode == 0x62 || opcode == 0x63 ||
      opcode == 0x64 || opcode == 0x67 || opcode == 0x6B || opcode == 0x6F ||
      opcode == 0x72 || opcode == 0x73 || opcode == 0x74 || opcode == 0x77 ||
      opcode == 0x7A || opcode == 0x7B || opcode == 0x7C || opcode == 0x7F ||
      opcode == 0x80 || opcode == 0x82 || opcode == 0x83 || opcode == 0x87 ||
      opcode == 0x89 || opcode == 0x8B || opcode == 0x8F || opcode == 0x92 ||
      opcode == 0x93 || opcode == 0x97 || opcode == 0x9B || opcode == 0x9C ||
      opcode == 0x9E || opcode == 0x9F || opcode == 0xA3 || opcode == 0xA7 ||
      opcode == 0xAB || opcode == 0xAF || opcode == 0xB2 || opcode == 0xB3 ||
      opcode == 0xB7 || opcode == 0xBB || opcode == 0xBF || opcode == 0xC2 ||
      opcode == 0xC3 || opcode == 0xC7 || opcode == 0xCB || opcode == 0xCF ||
      opcode == 0xD2 || opcode == 0xD3 || opcode == 0xD4 || opcode == 0xD7 ||
      opcode == 0xDA || opcode == 0xDB || opcode == 0xDC || opcode == 0xDF ||
      opcode == 0xE2 || opcode == 0xE3 || opcode == 0xE7 || opcode == 0xEB ||
      opcode == 0xEF || opcode == 0xF2 || opcode == 0xF3 || opcode == 0xF4 ||
      opcode == 0xF7 || opcode == 0xFA || opcode == 0xFB || opcode == 0xFC ||
      opcode == 0xFF) {

    static int illegalCount = 0;
    illegalCount++;
    printf("ILLEGAL OPCODE[%d]: $%02X at PC=$%04X\n", illegalCount, opcode,
           regPC - 1);
  }

  printf("  LEGAL OPCODE[%d]: $%02X at PC=$%04X\n", illegalCount, opcode,
         regPC - 1);
#endif

  // Decode and execute instruction
  switch (opcode) {
  // ADC - Add with Carry
  case 0x69:
    ADC(addrImmediate());
    break;
  case 0x65:
    ADC(addrZeroPage());
    break;
  case 0x75:
    ADC(addrZeroPageX());
    break;
  case 0x6D:
    ADC(addrAbsolute());
    break;
  case 0x7D:
    ADC(addrAbsoluteX());
    break;
  case 0x79:
    ADC(addrAbsoluteY());
    break;
  case 0x61:
    ADC(addrIndirectX());
    break;
  case 0x71:
    ADC(addrIndirectY());
    break;

  // AND - Logical AND
  case 0x29:
    AND(addrImmediate());
    break;
  case 0x25:
    AND(addrZeroPage());
    break;
  case 0x35:
    AND(addrZeroPageX());
    break;
  case 0x2D:
    AND(addrAbsolute());
    break;
  case 0x3D:
    AND(addrAbsoluteX());
    break;
  case 0x39:
    AND(addrAbsoluteY());
    break;
  case 0x21:
    AND(addrIndirectX());
    break;
  case 0x31:
    AND(addrIndirectY());
    break;

  // ASL - Arithmetic Shift Left
  case 0x0A:
    ASL_ACC();
    break;
  case 0x06:
    ASL(addrZeroPage());
    break;
  case 0x16:
    ASL(addrZeroPageX());
    break;
  case 0x0E:
    ASL(addrAbsolute());
    break;
  case 0x1E:
    ASL(addrAbsoluteX());
    break;

  // Branch instructions
  case 0x90:
    BCC();
    break;
  case 0xB0:
    BCS();
    break;
  case 0xF0:
    BEQ();
    break;
  case 0x30:
    BMI();
    break;
  case 0xD0:
    BNE();
    break;
  case 0x10:
    BPL();
    break;
  case 0x50:
    BVC();
    break;
  case 0x70:
    BVS();
    break;

  // BIT - Bit Test
  case 0x24:
    BIT(addrZeroPage());
    break;
  case 0x2C:
    BIT(addrAbsolute());
    break;

  // BRK - Force Interrupt
  case 0x00:
    BRK();
    break;

  // Flag instructions
  case 0x18:
    CLC();
    break;
  case 0xD8:
    CLD();
    break;
  case 0x58:
    CLI();
    break;
  case 0xB8:
    CLV();
    break;

  // CMP - Compare
  case 0xC9:
    CMP(addrImmediate());
    break;
  case 0xC5:
    CMP(addrZeroPage());
    break;
  case 0xD5:
    CMP(addrZeroPageX());
    break;
  case 0xCD:
    CMP(addrAbsolute());
    break;
  case 0xDD:
    CMP(addrAbsoluteX());
    break;
  case 0xD9:
    CMP(addrAbsoluteY());
    break;
  case 0xC1:
    CMP(addrIndirectX());
    break;
  case 0xD1:
    CMP(addrIndirectY());
    break;

  // CPX - Compare X
  case 0xE0:
    CPX(addrImmediate());
    break;
  case 0xE4:
    CPX(addrZeroPage());
    break;
  case 0xEC:
    CPX(addrAbsolute());
    break;

  // CPY - Compare Y
  case 0xC0:
    CPY(addrImmediate());
    break;
  case 0xC4:
    CPY(addrZeroPage());
    break;
  case 0xCC:
    CPY(addrAbsolute());
    break;

  // DEC - Decrement
  case 0xC6:
    DEC(addrZeroPage());
    break;
  case 0xD6:
    DEC(addrZeroPageX());
    break;
  case 0xCE:
    DEC(addrAbsolute());
    break;
  case 0xDE:
    DEC(addrAbsoluteX());
    break;

  // DEX, DEY - Decrement X, Y
  case 0xCA:
    DEX();
    break;
  case 0x88:
    DEY();
    break;

  case 0x02:
  case 0x12:
  case 0x22:
  case 0x32:
  case 0x42:
  case 0x52:
  case 0x62:
  case 0x72:
  case 0x92:
  case 0xB2:
  case 0xD2:
  case 0xF2:
    KIL();
    break;

  // EOR - Exclusive OR
  case 0x49:
    EOR(addrImmediate());
    break;
  case 0x45:
    EOR(addrZeroPage());
    break;
  case 0x55:
    EOR(addrZeroPageX());
    break;
  case 0x4D:
    EOR(addrAbsolute());
    break;
  case 0x5D:
    EOR(addrAbsoluteX());
    break;
  case 0x59:
    EOR(addrAbsoluteY());
    break;
  case 0x41:
    EOR(addrIndirectX());
    break;
  case 0x51:
    EOR(addrIndirectY());
    break;

  // INC - Increment
  case 0xE6:
    INC(addrZeroPage());
    break;
  case 0xF6:
    INC(addrZeroPageX());
    break;
  case 0xEE:
    INC(addrAbsolute());
    break;
  case 0xFE:
    INC(addrAbsoluteX());
    break;

  // INX, INY - Increment X, Y
  case 0xE8:
    INX();
    break;
  case 0xC8:
    INY();
    break;

  // JMP - Jump
  case 0x4C:
    JMP(addrAbsolute());
    break;
  case 0x6C:
    JMP(addrIndirect());
    break;

  // JSR - Jump to Subroutine
  case 0x20:
    JSR(addrAbsolute());
    break;

  // LDA - Load A
  case 0xA9:
    LDA(addrImmediate());
    break;
  case 0xA5:
    LDA(addrZeroPage());
    break;
  case 0xB5:
    LDA(addrZeroPageX());
    break;
  case 0xAD:
    LDA(addrAbsolute());
    break;
  case 0xBD:
    LDA(addrAbsoluteX());
    break;
  case 0xB9:
    LDA(addrAbsoluteY());
    break;
  case 0xA1:
    LDA(addrIndirectX());
    break;
  case 0xB1:
    LDA(addrIndirectY());
    break;

  // LDX - Load X
  case 0xA2:
    LDX(addrImmediate());
    break;
  case 0xA6:
    LDX(addrZeroPage());
    break;
  case 0xB6:
    LDX(addrZeroPageY());
    break;
  case 0xAE:
    LDX(addrAbsolute());
    break;
  case 0xBE:
    LDX(addrAbsoluteY());
    break;

  // LDY - Load Y
  case 0xA0:
    LDY(addrImmediate());
    break;
  case 0xA4:
    LDY(addrZeroPage());
    break;
  case 0xB4:
    LDY(addrZeroPageX());
    break;
  case 0xAC:
    LDY(addrAbsolute());
    break;
  case 0xBC:
    LDY(addrAbsoluteX());
    break;

  // LSR - Logical Shift Right
  case 0x4A:
    LSR_ACC();
    break;
  case 0x46:
    LSR(addrZeroPage());
    break;
  case 0x56:
    LSR(addrZeroPageX());
    break;
  case 0x4E:
    LSR(addrAbsolute());
    break;
  case 0x5E:
    LSR(addrAbsoluteX());
    break;

  // NOP - No Operation
  case 0xEA:
    NOP();
    break;

  // ORA - Logical OR
  case 0x09:
    ORA(addrImmediate());
    break;
  case 0x05:
    ORA(addrZeroPage());
    break;
  case 0x15:
    ORA(addrZeroPageX());
    break;
  case 0x0D:
    ORA(addrAbsolute());
    break;
  case 0x1D:
    ORA(addrAbsoluteX());
    break;
  case 0x19:
    ORA(addrAbsoluteY());
    break;
  case 0x01:
    ORA(addrIndirectX());
    break;
  case 0x11:
    ORA(addrIndirectY());
    break;

  // Stack operations
  case 0x48:
    PHA();
    break;
  case 0x08:
    PHP();
    break;
  case 0x68:
    PLA();
    break;
  case 0x28:
    PLP();
    break;

  // ROL - Rotate Left
  case 0x2A:
    ROL_ACC();
    break;
  case 0x26:
    ROL(addrZeroPage());
    break;
  case 0x36:
    ROL(addrZeroPageX());
    break;
  case 0x2E:
    ROL(addrAbsolute());
    break;
  case 0x3E:
    ROL(addrAbsoluteX());
    break;

  // ROR - Rotate Right
  case 0x6A:
    ROR_ACC();
    break;
  case 0x66:
    ROR(addrZeroPage());
    break;
  case 0x76:
    ROR(addrZeroPageX());
    break;
  case 0x6E:
    ROR(addrAbsolute());
    break;
  case 0x7E:
    ROR(addrAbsoluteX());
    break;

  // RTI - Return from Interrupt
  case 0x40:
    RTI();
    break;

  // RTS - Return from Subroutine
  case 0x60:
    RTS();
    break;

  // SBC - Subtract with Carry
  case 0xE9:
    SBC(addrImmediate());
    break;
  case 0xE5:
    SBC(addrZeroPage());
    break;
  case 0xF5:
    SBC(addrZeroPageX());
    break;
  case 0xED:
    SBC(addrAbsolute());
    break;
  case 0xFD:
    SBC(addrAbsoluteX());
    break;
  case 0xF9:
    SBC(addrAbsoluteY());
    break;
  case 0xE1:
    SBC(addrIndirectX());
    break;
  case 0xF1:
    SBC(addrIndirectY());
    break;

  // Set flag instructions
  case 0x38:
    SEC();
    break;
  case 0xF8:
    SED();
    break;
  case 0x78:
    SEI();
    break;

  // STA - Store A
  case 0x85:
    STA(addrZeroPage());
    break;
  case 0x95:
    STA(addrZeroPageX());
    break;
  case 0x8D:
    STA(addrAbsolute());
    break;
  case 0x9D:
    STA(addrAbsoluteX());
    break;
  case 0x99:
    STA(addrAbsoluteY());
    break;
  case 0x81:
    STA(addrIndirectX());
    break;
  case 0x91:
    STA(addrIndirectY());
    break;

  // STX - Store X
  case 0x86:
    STX(addrZeroPage());
    break;
  case 0x96:
    STX(addrZeroPageY());
    break;
  case 0x8E:
    STX(addrAbsolute());
    break;

  // STY - Store Y
  case 0x84:
    STY(addrZeroPage());
    break;
  case 0x94:
    STY(addrZeroPageX());
    break;
  case 0x8C:
    STY(addrAbsolute());
    break;

  // Transfer instructions
  case 0xAA:
    TAX();
    break;
  case 0xA8:
    TAY();
    break;
  case 0xBA:
    TSX();
    break;
  case 0x8A:
    TXA();
    break;
  case 0x9A:
    TXS();
    break;
  case 0x98:
    TYA();
    break;
  // Illegal/Undocumented opcodes commonly used by NES games
  case 0x0B:
  case 0x2B:
    ANC(addrImmediate());
    break; // ANC (AND + set carry)
  case 0x4B:
    ALR(addrImmediate());
    break; // ALR (AND + LSR)
  case 0x6B:
    ARR(addrImmediate());
    break; // ARR (AND + ROR)
  case 0x8B:
    XAA(addrImmediate());
    break; // XAA (unstable)
  case 0xAB:
    LAX(addrImmediate());
    break; // LAX (LDA + LDX)
  case 0xCB:
    AXS(addrImmediate());
    break; // AXS (A&X - immediate)
  case 0xEB:
    SBC(addrImmediate());
    break; // SBC (same as legal SBC)

  // ISC (INC + SBC) - very common
  case 0xE3:
    ISC(addrIndirectX());
    break;
  case 0xE7:
    ISC(addrZeroPage());
    break;
  case 0xEF:
    ISC(addrAbsolute());
    break;
  case 0xF3:
    ISC(addrIndirectY());
    break;
  case 0xF7:
    ISC(addrZeroPageX());
    break;
  case 0xFB:
    ISC(addrAbsoluteY());
    break; // This is your $FB!
  case 0xFF:
    ISC(addrAbsoluteX());
    break;

  // DCP (DEC + CMP) - common
  case 0xC3:
    DCP(addrIndirectX());
    break;
  case 0xC7:
    DCP(addrZeroPage());
    break;
  case 0xCF:
    DCP(addrAbsolute());
    break;
  case 0xD3:
    DCP(addrIndirectY());
    break;
  case 0xD7:
    DCP(addrZeroPageX());
    break;
  case 0xDB:
    DCP(addrAbsoluteY());
    break;
  case 0xDF:
    DCP(addrAbsoluteX());
    break;

  // LAX (LDA + LDX) - common
  case 0xA3:
    LAX(addrIndirectX());
    break;
  case 0xA7:
    LAX(addrZeroPage());
    break;
  case 0xAF:
    LAX(addrAbsolute());
    break;
  case 0xB3:
    LAX(addrIndirectY());
    break;
  case 0xB7:
    LAX(addrZeroPageY());
    break;
  case 0xBF:
    LAX(addrAbsoluteY());
    break;

  // SAX (A & X)
  case 0x83:
    SAX(addrIndirectX());
    break;
  case 0x87:
    SAX(addrZeroPage());
    break;
  case 0x8F:
    SAX(addrAbsolute());
    break;
  case 0x97:
    SAX(addrZeroPageY());
    break;

  // SLO (ASL + ORA)
  case 0x03:
    SLO(addrIndirectX());
    break;
  case 0x07:
    SLO(addrZeroPage());
    break;
  case 0x0F:
    SLO(addrAbsolute());
    break;
  case 0x13:
    SLO(addrIndirectY());
    break;
  case 0x17:
    SLO(addrZeroPageX());
    break;
  case 0x1B:
    SLO(addrAbsoluteY());
    break;
  case 0x1F:
    SLO(addrAbsoluteX());
    break;

  // RLA (ROL + AND)
  case 0x23:
    RLA(addrIndirectX());
    break;
  case 0x27:
    RLA(addrZeroPage());
    break;
  case 0x2F:
    RLA(addrAbsolute());
    break;
  case 0x33:
    RLA(addrIndirectY());
    break;
  case 0x37:
    RLA(addrZeroPageX());
    break;
  case 0x3B:
    RLA(addrAbsoluteY());
    break;
  case 0x3F:
    RLA(addrAbsoluteX());
    break;

  // SRE (LSR + EOR)
  case 0x43:
    SRE(addrIndirectX());
    break;
  case 0x47:
    SRE(addrZeroPage());
    break;
  case 0x4F:
    SRE(addrAbsolute());
    break;
  case 0x53:
    SRE(addrIndirectY());
    break;
  case 0x57:
    SRE(addrZeroPageX());
    break;
  case 0x5B:
    SRE(addrAbsoluteY());
    break;
  case 0x5F:
    SRE(addrAbsoluteX());
    break;

  // RRA (ROR + ADC)
  case 0x63:
    RRA(addrIndirectX());
    break;
  case 0x67:
    RRA(addrZeroPage());
    break;
  case 0x6F:
    RRA(addrAbsolute());
    break;
  case 0x73:
    RRA(addrIndirectY());
    break;
  case 0x77:
    RRA(addrZeroPageX());
    break;
  case 0x7B:
    RRA(addrAbsoluteY());
    break;
  case 0x7F:
    RRA(addrAbsoluteX());
    break;

  case 0x93:
    SHA(addrIndirectY());
    break; // SHA (A&X&H) indirect,Y
  case 0x9F:
    SHA(addrAbsoluteY());
    break; // SHA (A&X&H) absolute,Y

  // SHX (X & high byte)
  case 0x9E:
    SHX(addrAbsoluteY());
    break; // SHX (X&H) absolute,Y

  // SHY (Y & high byte)
  case 0x9C:
    SHY(addrAbsoluteX());
    break; // SHY (Y&H) absolute,X

  // TAS (A & X -> SP, then A & X & H)
  case 0x9B:
    TAS(addrAbsoluteY());
    break; // TAS absolute,Y

  // LAS (load A,X,SP from memory & SP)
  case 0xBB:
    LAS(addrAbsoluteY());
    break; // LAS absolute,Y

  // NOPs (various forms)
  case 0x1A:
  case 0x3A:
  case 0x5A:
  case 0x7A:
  case 0xDA:
  case 0xFA:
    NOP();
    break;
  case 0x80:
  case 0x82:
  case 0x89:
  case 0xC2:
  case 0xE2:
    regPC++;
    break; // NOP immediate
  case 0x04:
  case 0x44:
  case 0x64:
    regPC++;
    break; // NOP zero page
  case 0x0C:
    regPC += 2;
    break; // NOP absolute
  case 0x14:
  case 0x34:
  case 0x54:
  case 0x74:
  case 0xD4:
  case 0xF4:
    regPC++;
    break; // NOP zero page,X
  case 0x1C:
  case 0x3C:
  case 0x5C:
  case 0x7C:
  case 0xDC:
  case 0xFC:
    (void)addrAbsoluteX();  // NOP absolute,X (operand fetch sets page-cross penalty)
    break;

  default:
    std::cerr << "Unknown opcode: $" << std::hex << (int)opcode << " at PC=$"
              << (regPC - 1) << std::dec << std::endl;
    cycles = 2; // Default cycle count for unknown instructions
    break;
  }

  // Taken branches and page-crossing indexed reads take extra cycles
  cycles += extraCycles;
  if (pageCrossed) {
    switch (opcode) {
    // abs,X / abs,Y / (ind),Y reads: ADC AND CMP EOR LDA LDX LDY ORA SBC,
    // plus unofficial LAX and NOP abs,X
    case 0x7D: case 0x79: case 0x71: case 0x3D: case 0x39: case 0x31:
    case 0xDD: case 0xD9: case 0xD1: case 0x5D: case 0x59: case 0x51:
    case 0xBD: case 0xB9: case 0xB1: case 0xBE: case 0xBC: case 0x1D:
    case 0x19: case 0x11: case 0xFD: case 0xF9: case 0xF1: case 0xBF:
    case 0xB3: case 0x1C: case 0x3C: case 0x5C: case 0x7C: case 0xDC:
    case 0xFC:
      cycles++;
      break;
    default:
      break;
    }
  }

  // Update cycle counters
  totalCycles += cycles;
  frameCycles += cycles;
  masterCycles += cycles;
}

void WarpNES::catchUpPPU() {
  // The cycle-accurate loop already keeps PPU in sync

  // Simple sync check - just ensure we're not too far off
  uint64_t targetPPUCycles = masterCycles * 3;
  uint64_t currentPPUCycles = ppu->getCurrentCycles();

  // Only do very minor adjustments
  if (targetPPUCycles > currentPPUCycles) {
    uint64_t difference = targetPPUCycles - currentPPUCycles;
    if (difference < 10) { // Very small adjustments only
      ppu->addCycles(difference);
    }
  }

  ppuCycles = ppu->getCurrentCycles();
}

void WarpNES::checkPendingInterrupts() {
  // Handle MMC3 IRQ
  if (nesHeader.mapper == 40 && mapper40.irqPending) {
    printf("Checking pending interrupts\n");
    checkMapper40IRQ();
  }

  if (isMMC3Family() && mmc3.irqPending) {
    mmc3.irqPending = false;

    // Only trigger IRQ if not disabled
    if (!getFlag(FLAG_INTERRUPT)) {
      // Push PC and status to stack
      pushWord(regPC);
      pushByte(regP & ~FLAG_BREAK);
      setFlag(FLAG_INTERRUPT, true);

      // Jump to IRQ vector
      regPC = readWord(0xFFFE);

      totalCycles += 7; // IRQ takes 7 cycles
      frameCycles += 7;
    }
  }

  // Handle NMI
  if (nmiPending) {
    handleNMI();
    nmiPending = false;
  }
}

// ROM offset that a CPU read of $8000-$FFFF maps to, or -1 for open bus
int32_t WarpNES::prgOffset(uint16_t address) {
    // PRG ROM with FIXED MMC1 mapping
    if (nesHeader.mapper == 1) {
      // 16 KB bank for this half. On 512 KB boards (SUROM/SXROM) bit 4 of
      // the CHR bank register drives PRG A18, selecting the outer 256 KB.
      uint32_t banks16 = prgSize / 0x4000;
      uint32_t outer = (prgSize >= 0x80000 && (mmc1.chrBank0 & 0x10)) ? 16 : 0;
      uint32_t inner = mmc1.prgBank & 0x0F;
      bool hi = address >= 0xC000;
      uint32_t b;
      switch ((mmc1.control >> 2) & 0x03) {
      case 0: case 1: b = (inner & 0x0E) | (hi ? 1 : 0); break;
      case 2: b = hi ? inner : 0; break;
      default: b = hi ? 15 : inner; break;
      }
      b = (outer | b) % banks16;
      return (int32_t)(b * 0x4000 + (address & 0x3FFF));
    }
    if (false) {
      uint32_t romAddr;
      uint8_t totalBanks = prgSize / 0x4000;
      uint8_t prgMode = (mmc1.control >> 2) & 0x03;

      if (address < 0xC000) {
        // $8000-$BFFF
        switch (prgMode) {
        case 0:
        case 1:
          // 32KB mode
          romAddr = (mmc1.currentPRGBank * 0x8000) + (address - 0x8000);
          break;
        case 2:
          // Fixed first bank at $8000
          romAddr = address - 0x8000;
          break;
        case 3:
        default:
          // Switchable bank at $8000
          romAddr = (mmc1.currentPRGBank * 0x4000) + (address - 0x8000);
          break;
        }
      } else {
        // $C000-$FFFF
        switch (prgMode) {
        case 0:
        case 1:
          // 32KB mode
          romAddr = (mmc1.currentPRGBank * 0x8000) + (address - 0x8000);
          break;
        case 2:
          // Switchable bank at $C000 (bit 4 is PRG-RAM disable, not a bank bit)
          romAddr = (((mmc1.prgBank & 0x0F) % totalBanks) * 0x4000) + (address - 0xC000);
          break;
        case 3:
        default:
          uint8_t lastBank = totalBanks - 1;
          romAddr = (lastBank * 0x4000) + (address - 0xC000);
          break;
        }
      }

      // Bounds checking
      if (romAddr >= prgSize) {
        return -1;
      }

      return (int32_t)(romAddr);
    } else if (nesHeader.mapper == 0) {
      // NROM - simple mapping
      uint32_t romAddr = address - 0x8000;
      if (prgSize == 16384) {
        // 16KB ROM mirrored
        romAddr &= 0x3FFF;
      }
      if (romAddr < prgSize) {
        return (int32_t)(romAddr);
      }
    } else if (nesHeader.mapper == 2) {
      // UxROM mapping
      uint32_t romAddr;

      if (address < 0xC000) {
        // $8000-$BFFF: Switchable 16KB PRG bank
        romAddr = (uxrom.prgBank * 0x4000) + (address - 0x8000);
      } else {
        // $C000-$FFFF: Fixed to LAST 16KB PRG bank
        uint8_t totalBanks = prgSize / 0x4000;
        uint8_t lastBank = totalBanks - 1;
        romAddr = (lastBank * 0x4000) + (address - 0xC000);
      }

      if (romAddr < prgSize) {
        return (int32_t)(romAddr);
      }
    } else if (isMMC3Family()) {
      // MMC3 mapping - 8KB banks
      uint8_t bankIndex = (address - 0x8000) / 0x2000; // 0-3
      uint16_t bankOffset = (address - 0x8000) % 0x2000;
      uint32_t romAddr =
          (mmc3.currentPRGBanks[bankIndex] * 0x2000) + bankOffset;

      if (romAddr < prgSize) {
        return (int32_t)(romAddr);
      }
    } else if (nesHeader.mapper == 10) {
      // MMC4: 16 KB switchable at $8000, last 16 KB fixed at $C000
      uint32_t banks16 = prgSize / 0x4000;
      uint32_t bank = (address < 0xC000) ? (mmc2.prgBank % banks16) : (banks16 - 1);
      return (int32_t)(bank * 0x4000 + (address & 0x3FFF));
    } else if (nesHeader.mapper == 9) {
      // MMC2 mapping
      uint32_t romAddr;

      if (address < 0xA000) {
        // $8000-$9FFF: Switchable 8KB PRG bank
        romAddr = (mmc2.prgBank * 0x2000) + (address - 0x8000);
      } else if (address < 0xC000) {
        // $A000-$BFFF: Fixed to last 8KB of ROM - 3
        uint8_t totalBanks = prgSize / 0x2000; // 8KB banks
        romAddr = ((totalBanks - 3) * 0x2000) + (address - 0xA000);
      } else if (address < 0xE000) {
        // $C000-$DFFF: Fixed to last 8KB of ROM - 2
        uint8_t totalBanks = prgSize / 0x2000;
        romAddr = ((totalBanks - 2) * 0x2000) + (address - 0xC000);
      } else {
        // $E000-$FFFF: Fixed to last 8KB of ROM - 1
        uint8_t totalBanks = prgSize / 0x2000;
        romAddr = ((totalBanks - 1) * 0x2000) + (address - 0xE000);
      }

      if (romAddr < prgSize) {
        return (int32_t)(romAddr);
      }
    } else if (nesHeader.mapper == 7) {
      // AxROM - 32KB PRG banks
      uint32_t banks = prgSize / 0x8000;
      if (banks == 0) banks = 1;
      uint32_t romAddr = ((axromReg & 0x0F) % banks) * 0x8000 + (address - 0x8000);
      return (int32_t)(romAddr % prgSize);
    } else if (nesHeader.mapper == 66) {
      // GxROM mapping - 32KB PRG banks
      uint32_t romAddr = ((gxrom.prgBank * 0x8000) + (address - 0x8000)) % prgSize;
      return (int32_t)(romAddr);
    } else if (nesHeader.mapper == 3) {
      // CNROM - 32KB PRG ROM (no PRG banking)
      uint32_t romAddr = address - 0x8000;

      if (romAddr < prgSize) {
        return (int32_t)(romAddr);
      }
    } else if (nesHeader.mapper == 40) {
      // Mapper 40: Different banking layout for SMB2j
      uint32_t romAddr;
      uint8_t totalBanks = prgSize / 0x2000; // 8KB banks

      if (address < 0xA000) {
        // $8000-$9FFF: Switchable 8KB bank
        romAddr = (mapper40.prgBank * 0x2000) + (address - 0x8000);
      } else if (address < 0xC000) {
        // $A000-$BFFF: Fixed to last bank - 2
        uint8_t bank = totalBanks - 2;
        romAddr = (bank * 0x2000) + (address - 0xA000);
      } else if (address < 0xE000) {
        // $C000-$DFFF: Fixed to last bank - 1
        uint8_t bank = totalBanks - 1;
        romAddr = (bank * 0x2000) + (address - 0xC000);
      } else {
        // $E000-$FFFF: Fixed to last bank (vectors here)
        uint8_t bank = totalBanks - 1;
        romAddr = (bank * 0x2000) + (address - 0xE000);
      }

      if (romAddr < prgSize) {
        return (int32_t)(romAddr);
      }
    }
  return -1;
}

void WarpNES::refillPRGSlot(int slot) {
  uint16_t base = 0x8000 + slot * 0x2000;
  int32_t o0 = prgOffset(base);
  // Only cache slots that map linearly onto 8 KB of ROM
  bool linear = o0 >= 0 && o0 + 0x1FFF < (int32_t)prgSize &&
                prgOffset(base + 0x0400) == o0 + 0x0400 &&
                prgOffset(base + 0x1000) == o0 + 0x1000 &&
                prgOffset(base + 0x1FFF) == o0 + 0x1FFF;
  prgSlotPtr[slot] = linear ? prgROM + o0 : nullptr;
  prgSlotGen[slot] = prgMapGen;
}

// Everything readByte() (WarpNES.hpp) doesn't handle inline
uint8_t WarpNES::readBus(uint16_t address) {
  if (ext && address >= 0x4020) {
    if (address >= 0x8000) return ext->cpuRead(address);
    uint8_t v;
    if (ext->cpuReadLow(address, v)) return v;
  }
  if (nesHeader.mapper == 5 && address >= 0x5000) {
    return readMMC5(address);
  }
  if (address < 0x2000) {
    // RAM (mirrored every 2KB)
    return ram[address & 0x7FF];
  } else if (address < 0x4000) {
    // PPU registers (mirrored every 8 bytes)
    catchUpPPU();
    uint16_t ppuAddr = 0x2000 + (address & 0x7);
    return ppu->readRegister(ppuAddr);
  } else if (address < 0x4020) {
    // APU and I/O registers

    switch (address) {
    case 0x4015:
      syncAPU();
      return apu->readStatus();
    case 0x4016:
      if (fourScoreOn) return readFourScore(0);
      return controller1->readByte(PLAYER_1);
    case 0x4017: {
      if (zapperEnabled && zapper) {
        zapper->setLightDetected(zapperSeesLight());
        return zapper->readByte();
      } else {
        if (fourScoreOn) return readFourScore(1);
        return controller2->readByte(PLAYER_2);
      }
    }
    }

  } else if (address >= 0x6000 && address < 0x8000) {
    // PRG RAM area ($6000-$7FFF)
    if ((nesHeader.mapper == 1 && mmc1WramDisabled()) ||
        (isMMC3Family() && !mmc3WramReadable()))
      return address >> 8;  // disabled: open bus
    if (sramEnabled && sram) {
      uint16_t sramAddr = address - 0x6000;
      if (sramAddr < sramSize) {
        return sram[sramAddr];
      }
    }
    return 0; // Open bus if SRAM not available
  } else if (address >= 0x8000) {
    // PRG ROM through a per-8KB-slot pointer cache (rebuilt after any write
    // that could switch banks); prgOffset has the per-mapper mapping
    int slot = (address >> 13) & 3;
    if (prgSlotGen[slot] != prgMapGen) refillPRGSlot(slot);
    if (prgSlotPtr[slot]) return prgSlotPtr[slot][address & 0x1FFF];
    int32_t off = prgOffset(address);
    return off >= 0 ? prgROM[off] : 0;
  }

  return 0; // Open bus
}

// Everything writeByte() (WarpNES.hpp) doesn't handle inline
void WarpNES::writeByteSlow(uint16_t address, uint8_t value) {
  if (address >= 0x4020) prgMapGen++;  // may switch PRG banks
  if (ext && address >= 0x4020) {
    if (ext->hasAudio) syncAPU();
    bool handled = ext->cpuWrite(address, value);
    if (address >= 0x8000 || handled) return;
  }
  if (nesHeader.mapper == 5 && address >= 0x5000) {
    writeMMC5(address, value);
    return;
  }
    if (address < 0x2000) {
        ram[address & 0x7FF] = value;
    } else if (address < 0x4000) {
        // PPU registers
        ppu->writeRegister(0x2000 + (address & 0x7), value);
    } else if (address < 0x4020) {
        switch (address) {
        case 0x4014:
            ppu->writeDMA(value);
            totalCycles += 513; // OAM DMA stalls the CPU for 513 cycles
            break;

        case 0x4016:
            controller1->writeByte(value);
            controller2->writeByte(value);
            // Four Score: strobe high latches all four pads (and keeps
            // latching until it goes low again)
            fourScoreStrobe = (value & 1) != 0;
            if (fourScoreStrobe) {
                fourScoreShift[0] = fourScoreReport(0);
                fourScoreShift[1] = fourScoreReport(1);
            }
            break;

        default:
            syncAPU();
            apu->writeRegister(address, value);
            break;
        }
    } else if (address >= 0x6000 && address < 0x8000) {
        // PRG RAM area ($6000-$7FFF)
        if ((nesHeader.mapper == 1 && mmc1WramDisabled()) ||
            (isMMC3Family() && !mmc3WramWritable()))
            return;
        if (sramEnabled && sram) {
            uint16_t sramAddr = address - 0x6000;
            if (sramAddr < sramSize) {
                sram[sramAddr] = value;
                sramDirty = true;
            }
        }
    } else if (address >= 0x8000) {
        // Mapper registers - NSF files typically don't use mappers
        // but some might, so keep the existing mapper code
        if (nesHeader.mapper == 1) {
            writeMMC1Register(address, value);
        } else if (nesHeader.mapper == 7) {
            axromReg = value;
        } else if (nesHeader.mapper == 66) {
            writeGxROMRegister(address, value);
        } else if (nesHeader.mapper == 3) {
            writeCNROMRegister(address, value);
        } else if (isMMC3Family()) {
            writeMMC3Register(address, value);
        } else if (nesHeader.mapper == 2) {
            writeUxROMRegister(address, value);
        } else if (isMMC2Family()) {
            writeMMC2Register(address, value);
        } else if (nesHeader.mapper == 40) {
            writeMapper40Register(address, value);
        }
    }
}

void WarpNES::scaleBuffer16(uint16_t *nesBuffer, uint16_t *screenBuffer,
                            int screenWidth, int screenHeight) {
  // Clear screen with black
  for (int i = 0; i < screenWidth * screenHeight; i++) {
    screenBuffer[i] = 0x0000;
  }

  // Calculate scaling
  int scale_x = screenWidth / 256;
  int scale_y = screenHeight / 240;
  int scale = (scale_x < scale_y) ? scale_x : scale_y;
  if (scale < 1)
    scale = 1;

  int dest_w = 256 * scale;
  int dest_h = 240 * scale;
  int dest_x = (screenWidth - dest_w) / 2;
  int dest_y = (screenHeight - dest_h) / 2;

  // Simple scaling
  for (int y = 0; y < 240; y++) {
    for (int x = 0; x < 256; x++) {
      uint16_t pixel = nesBuffer[y * 256 + x];

      // Draw scale x scale block
      for (int sy = 0; sy < scale; sy++) {
        for (int sx = 0; sx < scale; sx++) {
          int screen_x = dest_x + x * scale + sx;
          int screen_y = dest_y + y * scale + sy;

          if (screen_x >= 0 && screen_x < screenWidth && screen_y >= 0 &&
              screen_y < screenHeight) {
            screenBuffer[screen_y * screenWidth + screen_x] = pixel;
          }
        }
      }
    }
  }
}

void WarpNES::render16(uint16_t *buffer) { ppu->render16(buffer); }

void WarpNES::renderScaled16(uint16_t *buffer, int screenWidth,
                             int screenHeight) {
  // First render the game using PPU scaling
  static uint16_t nesBuffer[256 * 240];
  // ppu->getFrameBuffer(nesBuffer);
  ppu->render16(nesBuffer);
  scaleBuffer16(nesBuffer, buffer, screenWidth, screenHeight);

  if (zapperEnabled && zapper) {
    // Get the raw mouse coordinates (these should be in NES coordinates 0-255,
    // 0-239)
    int nesMouseX = zapper->getMouseX();
    int nesMouseY = zapper->getMouseY();

    // Calculate scaling factors
    int scale_x = screenWidth / 256;
    int scale_y = screenHeight / 240;
    int scale = (scale_x < scale_y) ? scale_x : scale_y;
    if (scale < 1)
      scale = 1;

    // Calculate actual rendered game area
    int dest_w = 256 * scale;
    int dest_h = 240 * scale;
    int dest_x = (screenWidth - dest_w) / 2;
    int dest_y = (screenHeight - dest_h) / 2;

    // Convert NES coordinates to screen coordinates
    int screenMouseX = (nesMouseX * scale) + dest_x;
    int screenMouseY = (nesMouseY * scale) + dest_y;

    // Bounds check - make sure we're within the game area
    bool inGameArea =
        (screenMouseX >= dest_x && screenMouseX < dest_x + dest_w &&
         screenMouseY >= dest_y && screenMouseY < dest_y + dest_h);

    bool currentTrigger = zapper->isTriggerPressed();

    if (currentTrigger && inGameArea) {
      // Duck Hunt checks for light detection EVERY frame during trigger press
      // IMPORTANT: Check light BEFORE drawing crosshair so we don't detect our
      // own pixels!
      bool lightDetected = zapper->detectLightScaled(
          buffer, screenWidth, screenHeight, screenMouseX, screenMouseY, scale);

      // Set light detection immediately - no delay
      zapper->setLightDetected(lightDetected);

    } else if (!currentTrigger) {
      // Clear light when trigger not pressed
      zapper->setLightDetected(false);
    } else {
      // Trigger pressed but outside game area
      zapper->setLightDetected(false);
    }

    // NOW draw crosshair AFTER light detection - if in game area
    if (inGameArea) {
      zapper->drawCrosshairScaled(buffer, screenWidth, screenHeight,
                                  screenMouseX, screenMouseY, scale);
    }
  }
}

// Audio functions (delegate to APU)
void WarpNES::audioCallback(uint8_t *stream, int length) {
  apu->output(stream, length);
}

void WarpNES::toggleAudioMode() { apu->toggleAudioMode(); }

void WarpNES::setAudioFrameRate(double fps) { apu->setFrameRate(fps); }

bool WarpNES::isUsingMIDIAudio() const { return apu->isUsingMIDI(); }

void WarpNES::debugAudioChannels() { apu->debugAudio(); }

// Controller access
Controller &WarpNES::getController1() { return *controller1; }

Controller &WarpNES::getController2() { return *controller2; }

// ---- Four Score (nesdev wiki, "Four player adapters")
void WarpNES::setFourScore(bool on) {
  fourScoreOn = on;
  fourScoreShift[0] = fourScoreReport(0);
  fourScoreShift[1] = fourScoreReport(1);
}

void WarpNES::setFourScoreButtons(int pad, uint8_t buttons) {
  if (pad == 2 || pad == 3) fourScorePads[pad - 2] = buttons;
}

// One port's report, in read order from bit 0: bits 0-7 pad 1 or 2 (A, B,
// Select, Start, Up, Down, Left, Right), 8-15 pad 3 or 4, then the
// signature: read 19 is 1 on $4016, read 18 on $4017, the rest 0
uint32_t WarpNES::fourScoreReport(int port) const {
  const Controller &c = port == 0 ? *controller1 : *controller2;
#ifdef ALLEGRO_BUILD
  uint32_t pad = c.getButtonStates();   // (the same bit order)
#else
  Player who = port == 0 ? PLAYER_1 : PLAYER_2;
  uint32_t pad = 0;
  for (int b = 0; b < 8; b++)
    if (c.getButtonState(who, (ControllerButton)b)) pad |= 1u << b;
#endif
  return pad | ((uint32_t)fourScorePads[port] << 8) | (port == 0 ? 1u << 19 : 1u << 18);
}

uint8_t WarpNES::readFourScore(int port) {
  if (fourScoreStrobe) fourScoreShift[port] = fourScoreReport(port);
  uint8_t bit = fourScoreShift[port] & 1;
  if (!fourScoreStrobe) fourScoreShift[port] = (fourScoreShift[port] >> 1) | 0x800000;
  return 0x40 | bit;
}

// CPU state access
WarpNES::CPUState WarpNES::getCPUState() const {
  CPUState state;
  state.A = regA;
  state.X = regX;
  state.Y = regY;
  state.SP = regSP;
  state.PC = regPC;
  state.P = regP;
  state.cycles = totalCycles;
  return state;
}

uint8_t WarpNES::readMemory(uint16_t address) const {
  return const_cast<WarpNES *>(this)->readByte(address);
}

void WarpNES::writeMemory(uint16_t address, uint8_t value) {
  writeByte(address, value);
}

// Save states
#ifdef __DJGPP__
#include <fcntl.h>   // _use_lfn
#include <cctype>
// MS-DOS: "<game>.slot<N>.sav" as it is when long file names are available;
// otherwise an 8.3 name: the first 7 letters of the game and the slot
// number, e.g. "Super Mario Bros.slot1.sav" -> "SUPERMA1.SAV"
static std::string dosStateFileName(const std::string& filename)
{
  if (_use_lfn(filename.c_str())) return filename;

  std::string game = filename, slot;
  size_t p = filename.rfind(".slot");
  if (p != std::string::npos && p + 5 < filename.size()) {
    game = filename.substr(0, p);
    slot = filename.substr(p + 5, 1);
  } else {
    size_t dot = game.find_last_of('.');
    if (dot != std::string::npos) game = game.substr(0, dot);
  }
  std::string shortName;
  for (char c : game) {
    if (shortName.size() >= (slot.empty() ? 8u : 7u)) break;
    if (isalnum((unsigned char)c) || c == '_' || c == '-') shortName += (char)toupper((unsigned char)c);
  }
  if (shortName.empty()) shortName = "STATE";
  return shortName + slot + ".SAV";
}
#endif

bool WarpNES::saveStateToStream(std::ostream &file) {
  if (!romLoaded) {
    std::cerr << "Error: Cannot save state - no ROM loaded" << std::endl;
    return false;
  }

  // Use the existing EmulatorSaveState structure but add mapper data to
  // reserved space
  EmulatorSaveState state;
  memset(&state, 0, sizeof(state));

  // Header
  strcpy(state.header, "NESSAVE");
  state.version = 1; // Keep version 1 for compatibility

  // CPU state
  state.cpu_A = regA;
  state.cpu_X = regX;
  state.cpu_Y = regY;
  state.cpu_SP = regSP;
  state.cpu_P = regP;
  state.cpu_PC = regPC;
  state.cpu_cycles = totalCycles;

  // RAM
  memcpy(state.ram, ram, sizeof(ram));

  // Save PPU state
  if (ppu) {
    state.ppu_registers[0] = ppu->getControl();
    state.ppu_registers[1] = ppu->getMask();
    state.ppu_registers[2] = ppu->getStatus();
    state.ppu_registers[3] = ppu->getOAMAddr();
    state.ppu_registers[4] = ppu->getScrollX();
    state.ppu_registers[5] = ppu->getScrollY();
    state.ppu_registers[6] = (ppu->getVRAMAddress() >> 8) & 0xFF;
    state.ppu_registers[7] = ppu->getVRAMAddress() & 0xFF;

    // Save PPU memory
    memcpy(state.ppu_nametable, ppu->getVRAM(), 2048);
    memcpy(state.ppu_oam, ppu->getOAM(), 256);
    memcpy(state.ppu_palette, ppu->getPaletteRAM(), 32);
  }

  {
    file.write(reinterpret_cast<const char *>(&state), sizeof(state));

    // Write extended PPU state
    if (ppu) {
      // Write additional PPU timing state
      uint64_t ppuCycles = ppu->getCurrentCycles();
      int currentScanline = ppu->getCurrentScanline();
      int currentCycle = ppu->getCurrentCycle();
      bool inVBlank = ppu->isInVBlank();
      bool frameComplete = ppu->isFrameComplete();

      file.write(reinterpret_cast<const char *>(&ppuCycles), sizeof(ppuCycles));
      file.write(reinterpret_cast<const char *>(&currentScanline),
                 sizeof(currentScanline));
      file.write(reinterpret_cast<const char *>(&currentCycle),
                 sizeof(currentCycle));
      file.write(reinterpret_cast<const char *>(&inVBlank), sizeof(inVBlank));
      file.write(reinterpret_cast<const char *>(&frameComplete),
                 sizeof(frameComplete));
    }

    // Write mapper-specific data separately
    switch (nesHeader.mapper) {
    case 1:
      file.write(reinterpret_cast<const char *>(&mmc1), sizeof(mmc1));
      break;
    case 2:
      file.write(reinterpret_cast<const char *>(&uxrom), sizeof(uxrom));
      break;
    case 3:
      file.write(reinterpret_cast<const char *>(&cnrom), sizeof(cnrom));
      break;
    case 4:
      file.write(reinterpret_cast<const char *>(&mmc3), sizeof(mmc3));
      break;
    case 9:
      file.write(reinterpret_cast<const char *>(&mmc2), sizeof(mmc2));
      break;
    case 66:
      file.write(reinterpret_cast<const char *>(&gxrom), sizeof(gxrom));
      break;
    case 5:
      file.write(reinterpret_cast<const char *>(&mmc5), sizeof(mmc5));
      break;
    case 7:
      file.write(reinterpret_cast<const char *>(&axromReg), sizeof(axromReg));
      break;
    case 10:
      file.write(reinterpret_cast<const char *>(&mmc2), sizeof(mmc2));
      break;
    case 118:
      file.write(reinterpret_cast<const char *>(&mmc3), sizeof(mmc3));
      break;
    case 119:
      file.write(reinterpret_cast<const char *>(&mmc3), sizeof(mmc3));
      file.write(reinterpret_cast<const char *>(tqromChrRam), sizeof(tqromChrRam));
      break;
    default:
      if (ext) ext->saveState(file);
      break;
    }
    if (nesHeader.fourScreen) {
      file.write(reinterpret_cast<const char *>(ppu->getVRAM() + 2048), 2048);
    }

    // Writable memory that isn't covered above: CHR-RAM and PRG-RAM.
    // Appended at the end so older save files still load.
    if (nesHeader.chrROMPages == 0 && chrROM && chrSize) {
      file.write(reinterpret_cast<const char *>(chrROM), chrSize);
    }
    if (sram && sramSize) {
      file.write(reinterpret_cast<const char *>(sram), sramSize);
    }

  }
  return file.good();
}

void WarpNES::saveState(const std::string &filename) {
  if (!romLoaded) {
    std::cerr << "Error: Cannot save state - no ROM loaded" << std::endl;
    return;
  }
  std::string actualFilename;
#ifdef __DJGPP__
  actualFilename = userDataPath(dosStateFileName(filename));
#else
  actualFilename = userDataPath(filename);
#endif

  std::ofstream file(actualFilename, std::ios::binary);
  if (file.is_open() && saveStateToStream(file)) {
    file.close();
    std::cout << "Save state written to: " << actualFilename << std::endl;
  } else {
    std::cerr << "Error: Could not save state to: " << actualFilename
              << std::endl;
  }
}

// Snapshots kept in memory (rewind): same format as a save file
bool WarpNES::saveStateToBuffer(std::vector<uint8_t> &out) {
  std::ostringstream ss(std::ios::binary);
  if (!saveStateToStream(ss)) return false;
  const std::string &str = ss.str();
  out.assign(str.begin(), str.end());
  return true;
}

bool WarpNES::loadStateFromBuffer(const std::vector<uint8_t> &in) {
  if (in.empty()) return false;
  std::istringstream ss(std::string(in.begin(), in.end()), std::ios::binary);
  return loadStateFromStream(ss);
}


bool WarpNES::loadStateFromStream(std::istream &file) {
  prgMapGen++;
  if (!romLoaded) {
    std::cerr << "Error: Cannot load state - no ROM loaded" << std::endl;
    return false;
  }

  // Safety checks
  if (!ppu) {
    std::cerr << "Error: PPU not initialized" << std::endl;
    return false;
  }

  if (!apu) {
    std::cerr << "Error: APU not initialized" << std::endl;
    return false;
  }

  EmulatorSaveState state;
  file.read(reinterpret_cast<char *>(&state), sizeof(state));

  if (!file.good()) {
    std::cerr << "Error: Failed to read save state" << std::endl;
    return false;
  }

  // Validate header
  if (strcmp(state.header, "NESSAVE") != 0) {
    std::cerr << "Error: Invalid save state file" << std::endl;
    return false;
  }

  // Restore CPU state
  regA = state.cpu_A;
  regX = state.cpu_X;
  regY = state.cpu_Y;
  regSP = state.cpu_SP;
  regP = state.cpu_P;
  regPC = state.cpu_PC;
  totalCycles = state.cpu_cycles;
  frameCycles = 0; // Reset frame cycles

  // Restore RAM
  memcpy(ram, state.ram, sizeof(ram));

  // Restore PPU state
  if (ppu) {
    ppu->setControl(state.ppu_registers[0]);
    ppu->setMask(state.ppu_registers[1]);
    ppu->setStatus(state.ppu_registers[2]);
    ppu->setOAMAddr(state.ppu_registers[3]);
    ppu->setScrollX(state.ppu_registers[4]);
    ppu->setScrollY(state.ppu_registers[5]);

    uint16_t vramAddr = (state.ppu_registers[6] << 8) | state.ppu_registers[7];
    ppu->setVRAMAddress(vramAddr);

    // Restore PPU memory
    ppu->setVRAM(state.ppu_nametable);
    ppu->setOAM(state.ppu_oam);
    ppu->setPaletteRAM(state.ppu_palette);

    // Reset PPU state variables
    ppu->setWriteToggle(false);
    ppu->setDataBuffer(0);
    ppu->setSprite0Hit(false);
  }

  // Load extended PPU state
  if (ppu) {
    // Read additional PPU timing state
    uint64_t ppuCycles;
    int currentScanline;
    int currentCycle;
    bool inVBlank;
    bool frameComplete;

    if (file.read(reinterpret_cast<char *>(&ppuCycles), sizeof(ppuCycles))) {
      file.read(reinterpret_cast<char *>(&currentScanline),
                sizeof(currentScanline));
      file.read(reinterpret_cast<char *>(&currentCycle), sizeof(currentCycle));
      file.read(reinterpret_cast<char *>(&inVBlank), sizeof(inVBlank));
      file.read(reinterpret_cast<char *>(&frameComplete),
                sizeof(frameComplete));

      ppu->setCycles(ppuCycles);
      // Note: PPU doesn't have public setters for scanline/cycle state
      // We'll reset PPU timing state below instead
    }
  }

  // Load mapper-specific data
  switch (nesHeader.mapper) {
  case 1:
    if (file.read(reinterpret_cast<char *>(&mmc1), sizeof(mmc1))) {
      updateMMC1Banks();
    } else {
      std::cerr << "Warning: Could not read MMC1 state" << std::endl;
    }
    break;
  case 2:
    if (file.read(reinterpret_cast<char *>(&uxrom), sizeof(uxrom))) {
      // UxROM banks are already set in uxrom state
    } else {
      std::cerr << "Warning: Could not read UxROM state" << std::endl;
    }
    break;
  case 3:
    if (file.read(reinterpret_cast<char *>(&cnrom), sizeof(cnrom))) {
      // CNROM banks are already set in cnrom state
    } else {
      std::cerr << "Warning: Could not read CNROM state" << std::endl;
    }
    break;
  case 4:
    if (file.read(reinterpret_cast<char *>(&mmc3), sizeof(mmc3))) {
      updateMMC3Banks();
    } else {
      std::cerr << "Warning: Could not read MMC3 state" << std::endl;
    }
    break;
  case 9:
    if (file.read(reinterpret_cast<char *>(&mmc2), sizeof(mmc2))) {
      updateMMC2Banks();
    } else {
      std::cerr << "Warning: Could not read MMC2 state" << std::endl;
    }
    break;
  case 66:
    if (file.read(reinterpret_cast<char *>(&gxrom), sizeof(gxrom))) {
      // GxROM banks are already set in gxrom state
    } else {
      std::cerr << "Warning: Could not read GxROM state" << std::endl;
    }
    break;
  case 5:
    if (!file.read(reinterpret_cast<char *>(&mmc5), sizeof(mmc5))) {
      std::cerr << "Warning: Could not read MMC5 state" << std::endl;
    }
    break;
  case 7:
    if (!file.read(reinterpret_cast<char *>(&axromReg), sizeof(axromReg))) {
      std::cerr << "Warning: Could not read AxROM state" << std::endl;
    }
    break;
  case 10:
    if (file.read(reinterpret_cast<char *>(&mmc2), sizeof(mmc2))) updateMMC2Banks();
    break;
  case 118:
    if (file.read(reinterpret_cast<char *>(&mmc3), sizeof(mmc3))) updateMMC3Banks();
    break;
  case 119:
    if (file.read(reinterpret_cast<char *>(&mmc3), sizeof(mmc3))) updateMMC3Banks();
    file.read(reinterpret_cast<char *>(tqromChrRam), sizeof(tqromChrRam));
    break;
  default:
    if (ext) ext->loadState(file);
    break;
  }
  if (nesHeader.fourScreen) {
    file.read(reinterpret_cast<char *>(ppu->getVRAM() + 2048), 2048);
  }

  // CHR-RAM and PRG-RAM (absent in save files from older versions)
  if (nesHeader.chrROMPages == 0 && chrROM && chrSize) {
    std::vector<uint8_t> chr(chrSize);
    if (file.read(reinterpret_cast<char *>(chr.data()), chrSize)) {
      memcpy(chrROM, chr.data(), chrSize);
    }
  }
  if (sram && sramSize) {
    std::vector<uint8_t> ram(sramSize);
    if (file.read(reinterpret_cast<char *>(ram.data()), sramSize)) {
      memcpy(sram, ram.data(), sramSize);
    }
  }

  // Reset interrupt state
  nmiPending = false;
  masterCycles = totalCycles;
  ppuCycles = totalCycles * 3; // Rough PPU sync

  // Reset PPU cycle state
  ppuCycleState.scanline = 0;
  ppuCycleState.cycle = 0;
  ppuCycleState.inVBlank = false;
  ppuCycleState.renderingEnabled = false;

  return true;
}

std::string WarpNES::statePath(const std::string &filename) const {
#ifdef __DJGPP__
  return userDataPath(dosStateFileName(filename));
#else
  return userDataPath(filename);
#endif
}

bool WarpNES::stateExists(const std::string &filename) const {
  std::ifstream file(statePath(filename), std::ios::binary);
  return file.is_open();
}

bool WarpNES::loadState(const std::string &filename) {
  if (!romLoaded) {
    std::cerr << "Error: Cannot load state - no ROM loaded" << std::endl;
    return false;
  }
  std::string actualFilename;
#ifdef __DJGPP__
  actualFilename = userDataPath(dosStateFileName(filename));
#else
  actualFilename = userDataPath(filename);
#endif

  std::ifstream file(actualFilename, std::ios::binary);
  if (!file.is_open()) {
    std::cerr << "Error: Could not open save state: " << actualFilename
              << std::endl;
    return false;
  }
  if (!loadStateFromStream(file)) return false;
  std::cout << "Save state loaded from: " << actualFilename << std::endl;
  return true;
}

// CHR ROM access for PPU
uint8_t *WarpNES::getCHR() { return chrROM; }

uint8_t WarpNES::readData(uint16_t address) { return readByte(address); }

void WarpNES::writeData(uint16_t address, uint8_t value) {
  writeByte(address, value);
}

uint8_t WarpNES::readCHRData(uint16_t address) {
  if (address >= 0x2000)
    return 0;
  if (ext)
    return ext->chrRead(address);
  if (nesHeader.mapper == 119 && address < 0x2000) {
    // TQROM: bank values with bit 6 set select the 8 KB CHR-RAM
    uint8_t raw = mmc3RawCHRBank(address >> 10);
    if (raw & 0x40) return tqromChrRam[(raw & 7) * 0x400 + (address & 0x3FF)];
  }

  // Handle CHR reads based on mapper type
  switch (nesHeader.mapper) {
  case 0: // NROM
  {
    if (nesHeader.chrROMPages == 0) {
      // NROM with CHR-RAM - direct access
      if (address < chrSize) {
        return chrROM[address]; // chrROM is actually CHR-RAM
      }
    } else {
      // NROM with CHR-ROM - direct access, no banking
      if (address < chrSize) {
        return chrROM[address];
      }
    }
    return 0;
  }

  case 5: // MMC5
    if (nesHeader.chrROMPages == 0) {
      return address < chrSize ? chrROM[address] : 0;
    }
    return chrROM[mapMMC5CHR(address)];
  case 1: // MMC1
  {
    {
      // CHR-ROM - use banking
      uint32_t chrAddr;
      if (address < 0x1000) {
        // $0000-$0FFF: Use currentCHRBank0
        chrAddr = (mmc1.currentCHRBank0 * 0x1000) + address;
      } else {
        // $1000-$1FFF: Use currentCHRBank1
        chrAddr = (mmc1.currentCHRBank1 * 0x1000) + (address - 0x1000);
      }

      if (chrAddr < chrSize) {
        return chrROM[chrAddr];
      }
    }
    return 0;
  }
  case 2: // UxROM
  {
    // UxROM always uses CHR-RAM - direct access, no banking
    if (address < chrSize) {
      return chrROM[address]; // chrROM is actually CHR-RAM
    }
    return 0;
  }

  case 3: // CNROM
  {
    if (nesHeader.chrROMPages == 0) {
      // CNROM with CHR-RAM - direct access
      if (address < chrSize) {
        return chrROM[address];
      }
    } else {
      // CNROM with CHR-ROM - 8KB banking
      uint32_t chrAddr = ((cnrom.chrBank * 0x2000) + address) % chrSize;
      return chrROM[chrAddr];
    }
    return 0;
  }

  case 4: // MMC3
  case 118:
  case 119:
  {
    {
      // CHR-ROM or CHR-RAM, 1 KB banking
      uint8_t bankIndex = address / 0x400;   // Which 1KB bank (0-7)
      uint16_t bankOffset = address % 0x400; // Offset within bank

      if (bankIndex < 8) {
        uint8_t physicalBank = mmc3.currentCHRBanks[bankIndex];
        uint32_t chrAddr = (physicalBank * 0x400) + bankOffset;

        if (chrAddr >= chrSize) {

          chrAddr = chrAddr % chrSize;
        }

        return chrROM[chrAddr];
      }
    }
  }
  case 66: // GxROM
  {
    if (nesHeader.chrROMPages == 0) {
      // GxROM with CHR-RAM - direct access
      if (address < chrSize) {
        return chrROM[address];
      }
    } else {
      // GxROM with CHR-ROM - 8KB banking
      uint32_t chrAddr = ((gxrom.chrBank * 0x2000) + address) % chrSize;
      return chrROM[chrAddr];
    }
    return 0;
  }

  case 7: // AxROM
  {
    // AxROM uses CHR-RAM - direct access, no banking
    if (address < chrSize) {
      return chrROM[address]; // chrROM is actually CHR-RAM
    }
    return 0;
  }

  case 9: // MMC2
  case 10: // MMC4
  {
    if (nesHeader.chrROMPages == 0) {
      if (address < chrSize) {
        return chrROM[address];
      }
    } else {
      uint32_t chrAddr;

      if (address < 0x1000) {
        chrAddr = (mmc2.currentCHRBank0 * 0x1000) + address;
      } else {
        chrAddr = (mmc2.currentCHRBank1 * 0x1000) + (address - 0x1000);
      }

      if (chrAddr >= chrSize) {
        return 0;
      }

      uint8_t data = chrROM[chrAddr];
      return data;
    }
    return 0;
  }
  case 11: // Color Dreams
  {
    if (nesHeader.chrROMPages == 0) {
      // Color Dreams with CHR-RAM - direct access
      if (address < chrSize) {
        return chrROM[address];
      }
    } else {
      // Color Dreams with CHR-ROM - banking (implementation depends on variant)
      if (address < chrSize) {
        return chrROM[address]; // Simplified - no banking for now
      }
    }
    return 0;
  }

  case 13: // CPROM
  {
    // CPROM uses CHR-RAM with banking
    if (address < chrSize) {
      return chrROM[address]; // Direct access for now
    }
    return 0;
  }

  case 28: // Action 53
  case 30: // UNROM 512
  {
    // Modern homebrew mappers - usually CHR-RAM
    if (address < chrSize) {
      return chrROM[address]; // Direct access
    }
    return 0;
  }

  case 40: // Mapper 40
  {
    // Mapper 40 uses fixed CHR-ROM (no banking)
    if (address < chrSize) {
      return chrROM[address];
    }
    return 0;
  }

  default: {
    // Unknown mapper - handle gracefully
    if (nesHeader.chrROMPages == 0) {
      // Assume CHR-RAM with direct access
      if (address < chrSize) {
        return chrROM[address];
      }
    } else {
      // Assume CHR-ROM with direct access (no banking)
      if (address < chrSize) {
        return chrROM[address];
      }
    }

    return 0;
  }
  }
}
// CHR offset a pattern fetch maps to, or -1 when it isn't a plain read of
// chrROM (open bus, TQROM RAM, MMC2/MMC4 latch data, Mappers.cpp boards)
int32_t WarpNES::chrOffset(uint16_t address) {
  if (address >= 0x2000)
    return -1;
  if (ext)
    return -1;
  if (nesHeader.mapper == 119 && address < 0x2000) {
    // TQROM: bank values with bit 6 set select the 8 KB CHR-RAM
    uint8_t raw = mmc3RawCHRBank(address >> 10);
    if (raw & 0x40) return -1;
  }

  // Handle CHR reads based on mapper type
  switch (nesHeader.mapper) {
  case 0: // NROM
  {
    if (nesHeader.chrROMPages == 0) {
      // NROM with CHR-RAM - direct access
      if (address < chrSize) {
        return (int32_t)(address); // chrROM is actually CHR-RAM
      }
    } else {
      // NROM with CHR-ROM - direct access, no banking
      if (address < chrSize) {
        return (int32_t)(address);
      }
    }
    return -1;
  }

  case 5: // MMC5
    if (nesHeader.chrROMPages == 0) {
      return -1;
    }
    return (int32_t)(mapMMC5CHR(address));
  case 1: // MMC1
  {
    {
      // CHR-ROM - use banking
      uint32_t chrAddr;
      if (address < 0x1000) {
        // $0000-$0FFF: Use currentCHRBank0
        chrAddr = (mmc1.currentCHRBank0 * 0x1000) + address;
      } else {
        // $1000-$1FFF: Use currentCHRBank1
        chrAddr = (mmc1.currentCHRBank1 * 0x1000) + (address - 0x1000);
      }

      if (chrAddr < chrSize) {
        return (int32_t)(chrAddr);
      }
    }
    return -1;
  }
  case 2: // UxROM
  {
    // UxROM always uses CHR-RAM - direct access, no banking
    if (address < chrSize) {
      return (int32_t)(address); // chrROM is actually CHR-RAM
    }
    return -1;
  }

  case 3: // CNROM
  {
    if (nesHeader.chrROMPages == 0) {
      // CNROM with CHR-RAM - direct access
      if (address < chrSize) {
        return (int32_t)(address);
      }
    } else {
      // CNROM with CHR-ROM - 8KB banking
      uint32_t chrAddr = ((cnrom.chrBank * 0x2000) + address) % chrSize;
      return (int32_t)(chrAddr);
    }
    return -1;
  }

  case 4: // MMC3
  case 118:
  case 119:
  {
    {
      // CHR-ROM or CHR-RAM, 1 KB banking
      uint8_t bankIndex = address / 0x400;   // Which 1KB bank (0-7)
      uint16_t bankOffset = address % 0x400; // Offset within bank

      if (bankIndex < 8) {
        uint8_t physicalBank = mmc3.currentCHRBanks[bankIndex];
        uint32_t chrAddr = (physicalBank * 0x400) + bankOffset;

        if (chrAddr >= chrSize) {

          chrAddr = chrAddr % chrSize;
        }

        return (int32_t)(chrAddr);
      }
    }
  }
  case 66: // GxROM
  {
    if (nesHeader.chrROMPages == 0) {
      // GxROM with CHR-RAM - direct access
      if (address < chrSize) {
        return (int32_t)(address);
      }
    } else {
      // GxROM with CHR-ROM - 8KB banking
      uint32_t chrAddr = ((gxrom.chrBank * 0x2000) + address) % chrSize;
      return (int32_t)(chrAddr);
    }
    return -1;
  }

  case 7: // AxROM
  {
    // AxROM uses CHR-RAM - direct access, no banking
    if (address < chrSize) {
      return (int32_t)(address); // chrROM is actually CHR-RAM
    }
    return -1;
  }

  case 9: // MMC2
  case 10: // MMC4
  {
    if (nesHeader.chrROMPages == 0) {
      if (address < chrSize) {
        return (int32_t)(address);
      }
    } else {
      uint32_t chrAddr;

      if (address < 0x1000) {
        chrAddr = (mmc2.currentCHRBank0 * 0x1000) + address;
      } else {
        chrAddr = (mmc2.currentCHRBank1 * 0x1000) + (address - 0x1000);
      }

      if (chrAddr >= chrSize) {
        return -1;
      }

      uint8_t data = chrROM[chrAddr];
      return -1;
    }
    return -1;
  }
  case 11: // Color Dreams
  {
    if (nesHeader.chrROMPages == 0) {
      // Color Dreams with CHR-RAM - direct access
      if (address < chrSize) {
        return (int32_t)(address);
      }
    } else {
      // Color Dreams with CHR-ROM - banking (implementation depends on variant)
      if (address < chrSize) {
        return (int32_t)(address); // Simplified - no banking for now
      }
    }
    return -1;
  }

  case 13: // CPROM
  {
    // CPROM uses CHR-RAM with banking
    if (address < chrSize) {
      return (int32_t)(address); // Direct access for now
    }
    return -1;
  }

  case 28: // Action 53
  case 30: // UNROM 512
  {
    // Modern homebrew mappers - usually CHR-RAM
    if (address < chrSize) {
      return (int32_t)(address); // Direct access
    }
    return -1;
  }

  case 40: // Mapper 40
  {
    // Mapper 40 uses fixed CHR-ROM (no banking)
    if (address < chrSize) {
      return (int32_t)(address);
    }
    return -1;
  }

  default: {
    // Unknown mapper - handle gracefully
    if (nesHeader.chrROMPages == 0) {
      // Assume CHR-RAM with direct access
      if (address < chrSize) {
        return (int32_t)(address);
      }
    } else {
      // Assume CHR-ROM with direct access (no banking)
      if (address < chrSize) {
        return (int32_t)(address);
      }
    }

    return -1;
  }
  }
}

// 1 KB CHR page pointers for the renderer, rebuilt after any write that could
// switch banks (same counter as the PRG cache). Null = use readCHRData.
const uint8_t* WarpNES::chrPage(int page) {
  if (chrPagesGen != prgMapGen) {
    bool usable = !ext && !isMMC2Family() && nesHeader.mapper != 5 && nesHeader.mapper != 119;
    for (int p = 0; p < 8; p++) {
      const uint8_t* ptr = nullptr;
      if (usable) {
        int32_t o = chrOffset(p * 0x400);
        if (o >= 0 && o + 0x3FF < (int32_t)chrSize &&
            chrOffset(p * 0x400 + 0x200) == o + 0x200 &&
            chrOffset(p * 0x400 + 0x3FF) == o + 0x3FF)
          ptr = chrROM + o;
      }
      chrPagePtr[p] = ptr;
    }
    chrPagesGen = prgMapGen;
  }
  return chrPagePtr[page];
}

uint8_t WarpNES::readCHRDataFromBank(uint16_t address, uint8_t bank) {
  if (address >= 0x2000)
    return 0;

  // Calculate the address within the specified bank
  uint32_t chrAddr;

  if (nesHeader.mapper == 66) {
    // GxROM uses 8KB CHR banks
    chrAddr = (bank * 0x2000) + address;
  } else if (nesHeader.mapper == 4) {
    // MMC3 uses 1KB CHR banks
    chrAddr = (bank * 0x400) + (address % 0x400);
  } else if (nesHeader.mapper == 1) {
    // MMC1 uses 4KB CHR banks
    chrAddr = (bank * 0x1000) + (address % 0x1000);
  } else if (nesHeader.mapper == 3) {
    // CNROM uses 8KB CHR banks
    chrAddr = (bank * 0x2000) + address;
  } else if (nesHeader.mapper == 2) {
    // UxROM uses CHR-RAM (no banking) - ignore bank parameter
    chrAddr = address;
  } else {
    // Mapper 0 (NROM) - no banking
    chrAddr = address;
  }

  // Bounds check
  if (chrAddr < chrSize) {
    return chrROM[chrAddr];
  }

  return 0;
}

void WarpNES::enableZapper(bool enable) {
  zapperEnabled = enable;
  if (enable) {
    std::cout << "NES Zapper enabled" << std::endl;
  }
}

void WarpNES::setZapperState(int x, int y, bool trigger) {
  zapper->setMousePosition(x, y);
  zapper->setTriggerPressed(trigger);
}

// The Zapper's photodiode sees light while the TV beam is drawing a bright
// spot where it points, and for a while after (the phosphor glows and the
// sensor's output lingers): a bright pixel at the aim point on this frame,
// drawn within the last ~25 scanlines. Games such as Duck Hunt black out the
// screen, draw white boxes over the targets for one frame, and poll $4017
// while that frame is drawn, so it has to be judged at the time of the read.
bool WarpNES::zapperSeesLight() {
  int x = zapper->getMouseX(), y = zapper->getMouseY();
  if (x < 0 || y < 0 || x >= 256 || y >= 240) return false;

  int scanline = ppuCycleState.scanline;
  int cycle = ppuCycleState.cycle;
  // Last line already in the frame buffer: lines are drawn at dot 256
  int lastDrawn = (scanline < 240) ? (cycle >= 256 ? scanline : scanline - 1) : 239;
  if (scanline >= 261 || lastDrawn < 0) return false;   // new frame not drawn yet
  if (scanline < 240 && (lastDrawn < y || lastDrawn - y > 25)) return false;
  if (scanline >= 240 && scanline - y > 25) return false;

  const uint16_t* fb = ppu->getFrameBuffer();
  // A small area around the aim point, only lines that are drawn already
  for (int dy = -2; dy <= 2; dy++) {
    int yy = y + dy;
    if (yy < 0 || yy > lastDrawn || yy >= 240) continue;
    for (int dx = -2; dx <= 2; dx++) {
      int xx = x + dx;
      if (xx < 0 || xx >= 256) continue;
      uint16_t c = fb[yy * 256 + xx];
      int r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
      // brightness 0-255 (r, b out of 31; g out of 63)
      int lum = (r * 8 * 299 + g * 4 * 587 + b * 8 * 114) / 1000;
      if (lum >= 160) return true;
    }
  }
  return false;
}

void WarpNES::updateZapperInput(int mouseX, int mouseY, bool mousePressed) {
  if (!zapperEnabled)
    return;

  // Scale mouse coordinates from screen to NES resolution (256x240)
  // This will need to be adjusted based on actual screen scaling
  zapper->setMousePosition(mouseX, mouseY);
  zapper->setTriggerPressed(mousePressed);

  // Perform light detection on current frame
  if (mousePressed && currentFrameBuffer) {
    bool lightDetected =
        zapper->detectLight(currentFrameBuffer, 256, 240, mouseX, mouseY);
    zapper->setLightDetected(lightDetected);
  } else {
    zapper->setLightDetected(false);
  }
}

void WarpNES::handlePPUCHRRead(uint16_t address) {
  if (isMMC2Family()) {
    // Only check latch on actual PPU pattern table reads
    if (address < 0x2000) {
      checkMMC2CHRLatch(address, 0); // Keep tileID parameter for compatibility
    }
  }
}
