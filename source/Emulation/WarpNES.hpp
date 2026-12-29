#ifndef SMB_EMULATOR_HPP
#define SMB_EMULATOR_HPP

#include <atomic>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include "../Zapper.hpp"
#include "PPU.hpp"


// Forward declarations
class APU;
class PPU;
class PPUCycleAccurate;

class Controller;

/**
 * Dynamic 6502 CPU emulator for NES/SMB
 * Loads .nes ROM files and executes actual 6502 machine code
 */
class WarpNES {
public:
  WarpNES();
  ~WarpNES();
  // MMC1 control bits 0-1: 0=one-screen lower, 1=one-screen upper, 2=vertical, 3=horizontal
  // MMC3 $A000: 0=vertical, 1=horizontal
  uint8_t getMMC3Mirroring() const { return mmc3.mirroring; }
  bool getAxROMUpperNametable() const { return (axromReg & 0x10) != 0; }
  uint8_t getMMC1Mirroring() const { return mmc1.control & 0x03; }
  uint8_t getMMC2Mirroring() const { return mmc2.mirroring; }

  uint8_t* getPRGROM() { return prgROM; }
  uint32_t getPRGSize() const { return prgSize; }

  // Raw cheats below $8000 (Nestopia's "address/value/compare" codes; ROM
  // area codes are patched into PRG ROM by GameGenie instead). As Nestopia
  // does it: RAM ($0000-$1FFF) is written at the start of every frame, and
  // reads of $4020-$7FFF (cartridge RAM) return the value. With a compare,
  // only when the byte there currently equals it.
  struct CheatPoke {
    uint16_t address;
    uint8_t value;
    uint8_t compare;
    bool useCompare;
  };
  static const int MAX_CHEAT_POKES = 256;
  // Replaces the whole list (count 0 clears it). Safe to call while the
  // emulator runs on another thread.
  void setCheatPokes(const CheatPoke* list, int count);


  void checkCHRLatch(uint16_t address, uint8_t tileID);
  void checkSprite0Hit(int scanline, int cycle);
  uint8_t *getCHR();

  void enableZapper(bool enable);
  bool isZapperEnabled() const { return zapperEnabled; }
  Zapper &getZapper() { return *zapper; }
  void updateZapperInput(int mouseX, int mouseY, bool mousePressed);
  // Aim (NES pixels; x < 0: off the screen) and trigger, set by the front
  // end every frame. Light is worked out when the game reads $4017.
  void setZapperState(int x, int y, bool trigger);

  // Add these methods that PPU needs (same as SMBEngine)
  uint8_t readData(uint16_t address);
  void writeData(uint16_t address, uint8_t value);

  // ROM loading
  bool loadROM(const std::string &filename);
  void unloadROM();
  bool isROMLoaded() const { return romLoaded; }

  // Emulation control
  void reset();
  void update(); // Execute one frame worth of CPU cycles
  void step();   // Execute one instruction

  // Rendering
  void renderScaled16(uint16_t *buffer, int screenWidth, int screenHeight);
#ifndef __DJGPP__
  void render(uint32_t *buffer);
  void renderScaled32(uint32_t *buffer, int screenWidth, int screenHeight);
#else
  void render(unsigned int *buffer);
  void renderScaled32(unsigned int *buffer, int screenWidth, int screenHeight);
#endif
  void renderDirectFast(uint16_t *buffer, int screenWidth, int screenHeight);
  void render16(uint16_t *buffer);

  // Audio
  void audioCallback(uint8_t *stream, int length);
  void toggleAudioMode();
  void setAudioFrameRate(double fps);
  bool isUsingMIDIAudio() const;
  void debugAudioChannels();

  // Controllers
  Controller &getController1();
  Controller &getController2();

  // Four Score (the NES 4-player adapter) in both controller ports: after a
  // strobe, $4016 gives 24 bits (pad 1, pad 3, then the adapter's
  // signature) and $4017 the same for pads 2 and 4. Pads 1 and 2 come from
  // getController1/2() as always; the front end sets pads 3 and 4 every
  // frame (bit b = ControllerButton b). With the Zapper on, it keeps port 2.
  void setFourScore(bool on);
  bool isFourScore() const { return fourScoreOn; }
  void setFourScoreButtons(int pad, uint8_t buttons);   // pad 2 = player 3, 3 = player 4
  // The ROM's NES 2.0 header says it's played with the Four Score
  bool romWantsFourScore() const { return nesHeader.isNES2 && nesHeader.expansionDevice == 0x03; }

  // Save states
  void saveState(const std::string &filename);
  bool loadState(const std::string &filename);
  bool stateExists(const std::string &filename) const;   // (the same file loadState would open)
  std::string statePath(const std::string &filename) const;   // where saveState puts it (MS-DOS: 8.3)
  // Same data as a save file, but to/from any stream or a memory buffer
  bool saveStateToStream(std::ostream &out);
  bool loadStateFromStream(std::istream &in);
  bool saveStateToBuffer(std::vector<uint8_t> &out);
  bool loadStateFromBuffer(const std::vector<uint8_t> &in);

  // CPU state access (for debugging)
  struct CPUState {
    uint8_t A, X, Y, SP; // Registers
    uint16_t PC;         // Program Counter
    uint8_t P;           // Processor status flags
    uint64_t cycles;     // Total CPU cycles executed
  };

  CPUState getCPUState() const;
  uint8_t readMemory(uint16_t address) const;
  void writeMemory(uint16_t address, uint8_t value);
  uint8_t readCHRData(uint16_t address);
  uint8_t readCHRAbsolute(uint32_t offset) const { return chrSize ? chrROM[offset % chrSize] : 0; }
  uint8_t getCurrentCHRBank() const {
    if (nesHeader.mapper == 66)
      return gxrom.chrBank;
    return 0;
  }
  uint8_t getMapper() const { return nesHeader.mapper; }
  // Renderer fast path: pointer to 1 KB CHR page (0-7), or null
  const uint8_t* chrPage(int page);
  void writeCNROMRegister(uint16_t address, uint8_t value);
  uint8_t readCHRDataFromBank(uint16_t address, uint8_t bank);
  void writeCHRData(uint16_t address, uint8_t value);
  void updateCycleAccurate(); // For mappers that can change banks mid-frame
  void stepPPUCycle();        // Step PPU one cycle
  void checkMMC3IRQ();        // Check for MMC3 IRQ timing
  void forceSRAMSave();

  struct PPUCycleState {
    int scanline;
    int cycle;
    bool renderingEnabled;
    bool inVBlank;
    bool sprite0HitPending;
    int sprite0HitCycle;
    int sprite0HitScanline;

    // Additional timing state
    bool frameEven;
    int cpuCycleCounter;
    bool lastA12State; // For MMC3 A12 tracking
  } ppuCycleState;

  void scaleBuffer16(uint16_t *nesBuffer, uint16_t *screenBuffer,
                     int screenWidth, int screenHeight);

  void initializeSRAM();
  void loadSRAM();
  void saveSRAM();
  void cleanupSRAM();
  void handlePPUCHRRead(uint16_t address);
  // NES header info
  struct NESHeader {
    uint8_t prgROMPages; // 16KB pages
    uint8_t chrROMPages; // 8KB pages
    uint8_t mapper;      // Mapper number
    uint8_t mirroring;   // 0=horizontal, 1=vertical
    bool battery;        // Battery-backed RAM
    bool trainer;        // 512-byte trainer present
    uint8_t submapper = 0;   // NES 2.0 submapper
    bool isNES2 = false;
    bool fourScreen = false; // header byte 6 bit 3
    uint32_t chrRamSize = 0; // NES 2.0 CHR-RAM size (0 = unspecified)
    uint8_t expansionDevice = 0; // NES 2.0 byte 15: default controller (3 = Four Score)
  } nesHeader;
  class Mapper* ext = nullptr;  // mappers implemented in Mappers.cpp
  void createExtMapper();
  uint8_t mmc3RawCHRBank(int slot) const;
  bool isMMC3Family() const { return nesHeader.mapper == 4 || nesHeader.mapper == 118 || nesHeader.mapper == 119; }
  bool mmc1WramDisabled() const;
  bool mmc3WramReadable() const;
  bool mmc3WramWritable() const;
  bool isMMC2Family() const { return nesHeader.mapper == 9 || nesHeader.mapper == 10; }
  uint8_t tqromChrRam[0x2000];  // mapper 119: 8 KB CHR-RAM next to the CHR-ROM
  PPU* getPPU() { return ppu; }
  const std::string& getROMBaseName() const { return romBaseName; }

  bool loadNSF(const char* filename);
  void initNSFSong(uint8_t song_number);
  void callNSFPlayRoutine();

private:
  // 6502 CPU state
  uint8_t regA, regX, regY, regSP;
  uint16_t regPC;
  uint8_t regP; // Processor status: NV-BDIZC
  uint64_t totalCycles;
  uint64_t apuCycle = 0;     // CPU cycle the APU has been run up to
  void syncAPU();
  int extraCycles = 0;       // branch-taken / page-cross penalties for the current instruction
  bool pageCrossed = false;  // set by indexed addressing modes
  uint32_t frameCycles;  // not read anywhere; 32-bit so the per-instruction add is cheap on 32-bit CPUs

  // NES Zapper
  Zapper *zapper;
  bool zapperEnabled;
  uint16_t *currentFrameBuffer;
  bool isPixelBright(uint16_t pixelColor);
  // Status flag helpers
  enum StatusFlags {
    FLAG_CARRY = 0x01,
    FLAG_ZERO = 0x02,
    FLAG_INTERRUPT = 0x04,
    FLAG_DECIMAL = 0x08,
    FLAG_BREAK = 0x10,
    FLAG_UNUSED = 0x20,
    FLAG_OVERFLOW = 0x40,
    FLAG_NEGATIVE = 0x80
  };

  void setFlag(uint8_t flag, bool value);
  bool getFlag(uint8_t flag) const;
  void updateZN(uint8_t value);

  // Memory system
  uint8_t ram[0x2000]; // 8KB RAM (mirrored)
  uint8_t *prgROM;     // PRG ROM data
  uint8_t *chrROM;     // CHR ROM data
  uint32_t prgSize;    // PRG ROM size
  uint32_t chrSize;    // CHR ROM size
  bool romLoaded;

  // Components
  APU *apu;
  PPU *ppu;
  PPUCycleAccurate *ppuCycleAccurate;

  Controller *controller1;
  Controller *controller2;

  // Four Score: pads 3 and 4, each port's 24-bit report (read from bit 0;
  // ones come in from the top, so reads past 24 give 1) and the strobe
  bool fourScoreOn = false;
  uint8_t fourScorePads[2] = {0, 0};
  uint32_t fourScoreShift[2] = {0, 0};
  bool fourScoreStrobe = false;
  uint32_t fourScoreReport(int port) const;
  uint8_t readFourScore(int port);

  // Memory mapping
  // CPU bus. RAM and cached PRG ROM are handled here, inline, since every
  // opcode, operand and zero-page/stack access comes through; the rest
  // (registers, mappers, SRAM, open bus) goes to readByteSlow.
  inline uint8_t readByte(uint16_t address) {
    if (address < 0x2000) return ram[address & 0x7FF];
    // ext and MMC5 boards never fill the slot cache (readByteSlow returns
    // before refillPRGSlot for them, and createExtMapper clears it), so a
    // valid slot needs no further checks
    if (address >= 0x8000) {
      int slot = (address >> 13) & 3;
      if (prgSlotGen[slot] == prgMapGen && prgSlotPtr[slot])
        return prgSlotPtr[slot][address & 0x1FFF];
    }
    return readByteSlow(address);
  }
  inline uint8_t readByteSlow(uint16_t address) {
    uint8_t v = readBus(address);
    if (cheatReadHooks.load(std::memory_order_relaxed) && address >= 0x4020 && address < 0x8000)
      v = cheatRead(address, v);
    return v;
  }
  uint8_t readBus(uint16_t address);
  uint8_t cheatRead(uint16_t address, uint8_t data);
  void applyCheatPokes();
  CheatPoke cheatPokes[MAX_CHEAT_POKES];
  std::atomic<int> cheatPokeCount{0};
  std::atomic<int> cheatReadHooks{0};  // pokes at $4020-$7FFF
  bool zapperSeesLight();
  int32_t prgOffset(uint16_t address);
  void refillPRGSlot(int slot);
  // PRG read cache: slot pointers valid while prgSlotGen == prgMapGen
  const uint8_t* prgSlotPtr[4] = {nullptr, nullptr, nullptr, nullptr};
  uint32_t prgSlotGen[4] = {0, 0, 0, 0};
  uint32_t prgMapGen = 1;
  int32_t chrOffset(uint16_t address);
  const uint8_t* chrPagePtr[8] = {};
  uint32_t chrPagesGen = 0;
  inline void writeByte(uint16_t address, uint8_t value) {
    if (address < 0x2000) { ram[address & 0x7FF] = value; return; }
    writeByteSlow(address, value);
  }
  void writeByteSlow(uint16_t address, uint8_t value);
  uint16_t readWord(uint16_t address);
  void writeWord(uint16_t address, uint16_t value);

  // Stack operations
  void pushByte(uint8_t value);
  uint8_t pullByte();
  void pushWord(uint16_t value);
  uint16_t pullWord();

  // 6502 instruction execution
  void executeInstruction();
  uint8_t fetchByte();
  uint16_t fetchWord();

  // Addressing modes
  uint16_t addrImmediate();
  uint16_t addrZeroPage();
  uint16_t addrZeroPageX();
  uint16_t addrZeroPageY();
  uint16_t addrAbsolute();
  uint16_t addrAbsoluteX();
  uint16_t addrAbsoluteY();
  uint16_t addrIndirect();
  uint16_t addrIndirectX();
  uint16_t addrIndirectY();
  uint16_t addrRelative();

  // Instruction implementations
  void ADC(uint16_t addr);
  void AND(uint16_t addr);
  void ASL(uint16_t addr);
  void BCC();
  void BCS();
  void BEQ();
  void BIT(uint16_t addr);
  void BMI();
  void BNE();
  void BPL();
  void BRK();
  void BVC();
  void BVS();
  void CLC();
  void CLD();
  void CLI();
  void CLV();
  void CMP(uint16_t addr);
  void CPX(uint16_t addr);
  void CPY(uint16_t addr);
  void DEC(uint16_t addr);
  void DEX();
  void DEY();
  void EOR(uint16_t addr);
  void INC(uint16_t addr);
  void INX();
  void INY();
  void JMP(uint16_t addr);
  void JSR(uint16_t addr);
  void LDA(uint16_t addr);
  void LDX(uint16_t addr);
  void LDY(uint16_t addr);
  void LSR(uint16_t addr);
  void NOP();
  void ORA(uint16_t addr);
  void PHA();
  void PHP();
  void PLA();
  void PLP();
  void ROL(uint16_t addr);
  void ROR(uint16_t addr);
  void RTI();
  void RTS();
  void SBC(uint16_t addr);
  void SEC();
  void SED();
  void SEI();
  void STA(uint16_t addr);
  void STX(uint16_t addr);
  void STY(uint16_t addr);
  void TAX();
  void TAY();
  void TSX();
  void TXA();
  void TXS();
  void TYA();
  void SHA(uint16_t addr); // A & X & (high byte of address + 1)
  void SHX(uint16_t addr); // X & (high byte of address + 1)
  void SHY(uint16_t addr); // Y & (high byte of address + 1)
  void TAS(uint16_t addr); // A & X -> SP, then A & X & (high byte + 1)
  void LAS(uint16_t addr); // Load A,X,SP from memory & SP
  // Special addressing mode versions
  void ASL_ACC();
  void LSR_ACC();
  void ROL_ACC();
  void ROR_ACC();

  // ROM file parsing
  bool parseNESHeader(std::ifstream &file);
  bool loadPRGROM(std::ifstream &file);
  bool loadCHRROM(std::ifstream &file);

  // Interrupt handling
  void handleNMI();
  void handleIRQ();
  void handleRESET();

  // Timing
  static const int CYCLES_PER_FRAME = 29780; // NTSC timing

  // Instruction cycle counts (for accurate timing)
  static const uint8_t instructionCycles[256];

  // Illegal opcode implementations
  void ISC(uint16_t addr); // INC + SBC
  void DCP(uint16_t addr); // DEC + CMP
  void LAX(uint16_t addr); // LDA + LDX
  void SAX(uint16_t addr); // Store A & X
  void SLO(uint16_t addr); // ASL + ORA
  void RLA(uint16_t addr); // ROL + AND
  void SRE(uint16_t addr); // LSR + EOR
  void RRA(uint16_t addr); // ROR + ADC
  void ANC(uint16_t addr); // AND + set carry
  void ALR(uint16_t addr); // AND + LSR
  void ARR(uint16_t addr); // AND + ROR
  void XAA(uint16_t addr); // Unstable AND
  void AXS(uint16_t addr); // (A & X) - immediate
  void KIL();

  // Save state structure
  struct EmulatorSaveState {
    char header[8];  // "NESSAVE\0"
    uint8_t version; // Save state version

    // CPU state
    uint8_t cpu_A, cpu_X, cpu_Y, cpu_SP, cpu_P;
    uint16_t cpu_PC;
    uint64_t cpu_cycles;

    // RAM
    uint8_t ram[0x2000];

    // PPU state (will be expanded)
    uint8_t ppu_registers[8];
    uint8_t ppu_nametable[2048];
    uint8_t ppu_oam[256];
    uint8_t ppu_palette[32];

    // APU state (basic)
    uint8_t apu_registers[24];

    uint8_t reserved[64]; // Future expansion
  };

  struct MMC1State {
    uint8_t shiftRegister;
    uint8_t shiftCount;
    uint8_t control;
    uint8_t chrBank0;
    uint8_t chrBank1;
    uint8_t prgBank;
    uint8_t currentPRGBank;
    uint8_t currentCHRBank0;
    uint8_t currentCHRBank1;

    MMC1State() {
      shiftRegister = 0x10;
      shiftCount = 0;
      control = 0x0C;
      chrBank0 = 0;
      chrBank1 = 0;
      prgBank = 0;
      currentPRGBank = 0;
      currentCHRBank0 = 0;
      currentCHRBank1 = 0;
    }
  } mmc1;

  void writeMMC1Register(uint16_t address, uint8_t value);
  void updateMMC1Banks();

  struct GxROMState {
    uint8_t prgBank; // Current PRG bank (32KB)
    uint8_t chrBank; // Current CHR bank (8KB)

    GxROMState() {
      prgBank = 0;
      chrBank = 0;
    }
  } gxrom;

  // Mapper 7 (AxROM): one register, written anywhere in $8000-$FFFF.
  //   bits 0-3: 32KB PRG bank, bit 4: one-screen nametable (0 lower, 1 upper)
  uint8_t axromReg = 0;

  struct CNROMState {
    uint8_t chrBank; // Current CHR bank (8KB)

    CNROMState() { chrBank = 0; }
  } cnrom;

  void writeGxROMRegister(uint16_t address, uint8_t value);

  struct MMC3State {
    uint8_t bankSelect;    // $8000-$9FFE (even)
    uint8_t bankData[8];   // Bank data registers
    uint8_t mirroring;     // $A000-$BFFE (even)
    uint8_t prgRamProtect; // $A001-$BFFF (odd)
    uint8_t irqLatch;      // $C000-$DFFE (even)
    uint8_t irqCounter;    // Internal counter
    bool irqEnable;        // $E000-$FFFE (even)
    bool irqReload;        // Flag to reload counter
    bool irqPending;
    // Current bank mappings
    uint8_t currentPRGBanks[4]; // 8KB banks at $8000, $A000, $C000, $E000
    uint8_t currentCHRBanks[8]; // 1KB banks at $0000-$1FFF

    MMC3State() {
      bankSelect = 0;
      for (int i = 0; i < 8; i++)
        bankData[i] = 0;
      mirroring = 0;
      prgRamProtect = 0;
      irqLatch = 0;
      irqCounter = 0;
      irqEnable = false;
      irqReload = false;
      irqPending = false;
      // Initialize bank mappings
      for (int i = 0; i < 4; i++)
        currentPRGBanks[i] = 0;
      for (int i = 0; i < 8; i++)
        currentCHRBanks[i] = 0;
    }
  } mmc3;

  void writeMMC3Register(uint16_t address, uint8_t value);
  void updateMMC3Banks();
  void stepMMC3IRQ(); // Call this during PPU rendering

  bool mmc3IRQPending() const { return mmc3.irqCounter == 0 && mmc3.irqEnable; }

  struct UxROMState {
    uint8_t prgBank; // Current switchable PRG bank (16KB)

    UxROMState() {
      prgBank = 0; // Start with bank 0
    }
  } uxrom;

  void writeUxROMRegister(uint16_t address, uint8_t value);
  void updateFrameBased();

  // PPU cycle stepping methods
  void stepPPUFetchNametable();
  void stepPPUFetchAttribute();
  void stepPPUFetchPatternLow();
  void stepPPUFetchPatternHigh();
  void stepPPUSpriteEvaluation();
  void stepPPUEndOfScanline(int scanline);

  // Enhanced MMC3 methods
  void stepMMC3A12Transition(bool a12High);
  void checkMMC3IRQ(int scanline, int cycle); // Enhanced version

  // Additional timing state
  uint64_t ppuCycles; // Total PPU cycles executed
  bool nmiPending;    // NMI waiting to be processed
  int nmiDelay;       // Cycles until NMI triggers

  uint64_t masterCycles;
  // PPU dots the CPU is ahead (-) or behind (+), kept from frame to frame:
  // a frame isn't a whole number of CPU cycles (89341.5 dots / 3)
  int cpuCycleDebt = 0;

  void catchUpPPU();
  void checkPendingInterrupts();
  uint8_t *sram;           // 8KB SRAM for battery saves
  uint32_t sramSize;       // SRAM size (usually 8KB)
  bool sramEnabled;        // SRAM read/write enabled
  bool sramDirty;          // SRAM has been written to
  std::string romBaseName; // Base ROM filename for save files

  struct MMC2State {
    uint8_t prgBank;
    uint8_t chrBank0FD;
    uint8_t chrBank0FE;
    uint8_t chrBank1FD;
    uint8_t chrBank1FE;
    bool latch0;
    bool latch1;
    uint8_t mirroring;

    uint8_t currentCHRBank0;
    uint8_t currentCHRBank1;

    MMC2State() {
      prgBank = 0;
      chrBank0FD = 0;
      chrBank0FE = 0;
      chrBank1FD = 0;
      chrBank1FE = 0;
      // CRITICAL: Initialize latches to FE state like FCEUX
      latch0 = true; // Start with FE state (not FD)
      latch1 = true; // Start with FE state (not FD)
      mirroring = 0;
      currentCHRBank0 = 0;
      currentCHRBank1 = 0;
    }
  } mmc2;

  void writeMMC2Register(uint16_t address, uint8_t value);
  void updateMMC2Banks();
  void checkMMC2CHRLatch(uint16_t address, uint8_t tileID);

  // Mapper 44
  struct Mapper40State {
    uint16_t irqCounter;  // 13-bit counter (CD4020)
    bool irqEnable;
    bool irqPending;
    uint8_t prgBank;
    
    Mapper40State() {
        irqCounter = 0;
        irqEnable = false;
        irqPending = false;
        prgBank = 0;
    }
  } mapper40;

  // Mapper 5 (MMC5)
  struct MMC5State {
    uint8_t prgMode;          // $5100
    uint8_t chrMode;          // $5101
    uint8_t ramProtect1;      // $5102
    uint8_t ramProtect2;      // $5103
    uint8_t exramMode;        // $5104
    uint8_t ntMapping;        // $5105
    uint8_t fillTile;         // $5106
    uint8_t fillAttr;         // $5107
    uint8_t prgRegs[5];       // $5113-$5117
    uint16_t chrA[8];         // $5120-$5127 (sprites, or everything in 8x8 mode)
    uint16_t chrB[4];         // $5128-$512B (background in 8x16 mode)
    uint8_t chrUpper;         // $5130
    bool lastSetB;            // last CHR register written was in the B set
    uint8_t irqTarget;        // $5203
    bool irqEnable;           // $5204 write bit 7
    bool irqPending;
    bool inFrame;
    uint8_t scanlineCounter;
    uint8_t mulA, mulB;       // $5205/$5206
    uint8_t exram[1024];      // $5C00-$5FFF
    bool fetchingSprites;     // set by the PPU while fetching sprite patterns

    MMC5State() {
      prgMode = 3; chrMode = 0; ramProtect1 = ramProtect2 = 0; exramMode = 0;
      ntMapping = 0; fillTile = 0; fillAttr = 0;
      for (int i = 0; i < 5; i++) prgRegs[i] = 0xFF;
      prgRegs[0] = 0;
      for (int i = 0; i < 8; i++) chrA[i] = i;
      for (int i = 0; i < 4; i++) chrB[i] = i;
      chrUpper = 0; lastSetB = false;
      irqTarget = 0; irqEnable = false; irqPending = false; inFrame = false; scanlineCounter = 0;
      mulA = mulB = 0xFF;
      for (int i = 0; i < 1024; i++) exram[i] = 0;
      fetchingSprites = false;
    }
  } mmc5;

  uint8_t readMMC5(uint16_t address);
  void writeMMC5(uint16_t address, uint8_t value);
  bool mapMMC5PRG(uint16_t address, uint32_t& offset, bool& isRam);
  uint32_t mapMMC5CHR(uint16_t address);
  void stepMMC5Scanline(int scanline, int cycle);

public:
  // PPU-side MMC5 hooks
  uint8_t mmc5NametableRead(uint16_t address, const uint8_t* ciram);
  void mmc5NametableWrite(uint16_t address, uint8_t value, uint8_t* ciram);
  bool mmc5ExtendedAttributes() const { return nesHeader.mapper == 5 && mmc5.exramMode == 1; }
  uint8_t mmc5ExramByte(uint16_t index) const { return mmc5.exram[index & 0x3FF]; }
  uint8_t mmc5ChrUpper() const { return mmc5.chrUpper; }
  void setMMC5SpriteFetch(bool sprites) { mmc5.fetchingSprites = sprites; }
private:

  void writeMapper40Register(uint16_t address, uint8_t value);
  void stepMapper40IRQ();
  void checkMapper40IRQ();

  bool isNSF;
  uint16_t nsf_init_addr;
  uint16_t nsf_play_addr;
  uint8_t nsf_total_songs;
  uint8_t nsf_current_song;
  int nsf_frame_counter;

};

#endif // SMB_EMULATOR_HPP
