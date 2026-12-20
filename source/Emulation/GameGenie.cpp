#include "GameGenie.hpp"
#include <iostream>
#include <iomanip>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

GameGenie::GameGenie(WarpNES* nes) : nesEmulator(nes) {
    // Initialize the Game Genie decode table
    // Game Genie uses a specific character encoding
    decodeTable['A'] = 0x0; decodeTable['P'] = 0x1; decodeTable['Z'] = 0x2; decodeTable['L'] = 0x3;
    decodeTable['G'] = 0x4; decodeTable['I'] = 0x5; decodeTable['T'] = 0x6; decodeTable['Y'] = 0x7;
    decodeTable['E'] = 0x8; decodeTable['O'] = 0x9; decodeTable['X'] = 0xA; decodeTable['U'] = 0xB;
    decodeTable['K'] = 0xC; decodeTable['S'] = 0xD; decodeTable['V'] = 0xE; decodeTable['N'] = 0xF;
}

GameGenie::~GameGenie() {
    clearAllCodes();
}

bool GameGenie::addCode(const std::string& code, const std::string& description, bool enabled) {
    GameGenieCode ggCode;
    std::string key;
    if (parseRawCode(code, ggCode)) {
        // $2000-$401F are the PPU, sound and I/O registers: not RAM to keep
        // a value in, and not ROM to patch
        if (ggCode.address >= 0x2000 && ggCode.address < 0x4020) {
            std::cerr << "Unsupported cheat address (registers): " << code << std::endl;
            return false;
        }
        key = formatRawCode(ggCode.address, ggCode.value, ggCode.hasCompare, ggCode.compareValue);
    } else {
        if (!isValidCode(code)) {
            std::cerr << "Invalid Game Genie code: " << code << std::endl;
            return false;
        }
        if (!decodeCode(code, ggCode)) {
            std::cerr << "Failed to decode Game Genie code: " << code << std::endl;
            return false;
        }
        key = cleanupCode(code);
    }

    ggCode.originalCode = key;
    ggCode.description = description;
    ggCode.enabled = enabled;

    // Check if code already exists
    auto it = std::find_if(codes.begin(), codes.end(),
        [&](const GameGenieCode& existing) {
            return existing.originalCode == key;
        });

    GameGenieCode* stored;
    if (it != codes.end()) {
        // Update existing code: put the ROM back first, so the original
        // value is captured again rather than the patched one
        if (it->enabled) restoreCode(*it);
        *it = ggCode;
        stored = &*it;
        std::cout << "Updated Game Genie code: " << code << " - " << description << std::endl;
    } else {
        // Add new code
        codes.push_back(ggCode);
        stored = &codes.back();
        std::cout << "Added Game Genie code: " << code << " - " << description << std::endl;
    }

    // Apply through the stored copy: applyCode records the original ROM
    // value in it, which disabling or removing the code needs to restore
    if (stored->enabled) applyCode(*stored);
    syncPokes();
    return true;
}

bool GameGenie::removeCode(const std::string& code) {
    auto it = std::find_if(codes.begin(), codes.end(),
        [&](const GameGenieCode& existing) {
            GameGenieCode raw;
            if (parseRawCode(code, raw))
                return existing.originalCode == formatRawCode(raw.address, raw.value, raw.hasCompare, raw.compareValue);
            return existing.originalCode == cleanupCode(code);
        });

    if (it != codes.end()) {
        if (it->enabled) restoreCode(*it);
        codes.erase(it);
        syncPokes();
        std::cout << "Removed Game Genie code: " << code << std::endl;
        return true;
    }

    return false;
}

void GameGenie::enableCode(const std::string& code, bool enable) {
    auto it = std::find_if(codes.begin(), codes.end(),
        [&](const GameGenieCode& existing) {
            GameGenieCode raw;
            if (parseRawCode(code, raw))
                return existing.originalCode == formatRawCode(raw.address, raw.value, raw.hasCompare, raw.compareValue);
            return existing.originalCode == cleanupCode(code);
        });

    if (it != codes.end()) {
        if (it->enabled != enable) {
            it->enabled = enable;
            if (enable) {
                applyCode(*it);
                std::cout << "Enabled Game Genie code: " << code << std::endl;
            } else {
                restoreCode(*it);
                std::cout << "Disabled Game Genie code: " << code << std::endl;
            }
            syncPokes();
        }
    }
}

void GameGenie::clearAllCodes() {
    // Restore all original values before clearing
    for (const auto& code : codes) {
        if (code.enabled) {
            restoreCode(code);
        }
    }
    codes.clear();
    syncPokes();
    std::cout << "Cleared all Game Genie codes" << std::endl;
}

void GameGenie::listCodes() const {
    if (codes.empty()) {
        std::cout << "No Game Genie codes loaded." << std::endl;
        return;
    }

    std::cout << "=== Game Genie Codes ===" << std::endl;
    for (size_t i = 0; i < codes.size(); i++) {
        const auto& code = codes[i];
        std::cout << std::setw(2) << (i + 1) << ". " 
                  << code.originalCode << " "
                  << (code.enabled ? "[ON] " : "[OFF]")
                  << "- " << code.description << std::endl;
        std::cout << "    Address: $" << std::hex << std::uppercase 
                  << code.address << ", Value: $" << std::setw(2) 
                  << std::setfill('0') << (int)code.value;
        if (code.hasCompare) {
            std::cout << ", Compare: $" << std::setw(2) << (int)code.compareValue;
        }
        std::cout << std::dec << std::endl;
    }
}

bool GameGenie::isValidCode(const std::string& code) const {
    // Remove any spaces or dashes
    std::string cleanCode = cleanupCode(code);
    
    // Game Genie codes are either 6 or 8 characters long
    if (cleanCode.length() != 6 && cleanCode.length() != 8) {
        return false;
    }

    // Check if all characters are valid Game Genie characters
    // Use the decode table instead of hardcoded string to ensure consistency
    for (char c : cleanCode) {
        char upperC = std::toupper(c);
        if (decodeTable.find(upperC) == decodeTable.end()) {
            return false;
        }
    }

    return true;
}

std::string GameGenie::cleanupCode(const std::string& code) const {
    std::string result;
    for (char c : code) {
        if (std::isalpha(c)) {
            result += std::toupper(c);
        }
    }
    return result;
}

bool GameGenie::decodeCode(const std::string& code, GameGenieCode& ggCode) const {
    std::string cleanCode = cleanupCode(code);
    
    if (cleanCode.length() == 6) {
        return decode6LetterCode(cleanCode, ggCode);
    } else if (cleanCode.length() == 8) {
        return decode8LetterCode(cleanCode, ggCode);
    }
    
    return false;
}

bool GameGenie::decode6LetterCode(const std::string& code, GameGenieCode& ggCode) const {
    if (code.length() != 6) {
        std::cerr << "Error: Code length is not 6\n";
        return false;
    }

    ggCode.hasCompare = false;

    // Official Game Genie character table
    static const std::string table = "APZLGITYEOXUKSVN";

    int n[6];
    std::cout << "Decoding Game Genie code: " << code << "\n";

    // Translate each character to its nibble value (index in table)
    for (int i = 0; i < 6; ++i) {
        char c = std::toupper(code[i]);
        size_t pos = table.find(c);
        if (pos == std::string::npos) {
            std::cerr << "Error: Invalid character '" << c << "' at position " << i << "\n";
            return false;
        }
        n[i] = static_cast<int>(pos);  // This is the actual nibble value
        std::cout << "  Char '" << c << "' → nibble value " << std::hex << n[i] << "\n";
    }

    // Decode address (from your original C logic)
    int address_int = 0x8000 +
        (((n[3] & 7) << 12) |
         ((n[5] & 7) << 8)  |
         ((n[4] & 8) << 8)  |
         ((n[2] & 7) << 4)  |
         ((n[1] & 8) << 4)  |
         (n[4] & 7)         |
         (n[3] & 8));

    std::cout << "Decoded address = 0x" << std::hex << address_int << " (" << std::dec << address_int << ")\n";

    // Decode value (from your original C logic)
    int data_int =
        ((n[1] & 7) << 4) |
        ((n[0] & 8) << 4) |
        (n[0] & 7)       |
        (n[5] & 8);

    std::cout << "Decoded value = 0x" << std::hex << data_int << "\n";

    // Validate and assign
    if (address_int >= 0x8000) {
        ggCode.address = static_cast<uint16_t>(address_int);
        ggCode.value = static_cast<uint8_t>(data_int);
        std::cout << "Game Genie code decoded successfully\n";
        return true;
    }

    std::cerr << "Error: Decoded address is below 0x8000, invalid for PRG ROM patch\n";
    return false;
}



bool GameGenie::decode8LetterCode(const std::string& code, GameGenieCode& ggCode) const {
    if (code.length() != 8) {
        std::cerr << "Error: Code length is not 8\n";
        return false;
    }

    ggCode.hasCompare = true;

    // Official Game Genie character table (same as 6-letter)
    static const std::string table = "APZLGITYEOXUKSVN";

    int n[8];
    std::cout << "Decoding 8-letter Game Genie code: " << code << "\n";

    // Translate each character to its nibble value (index in table)
    for (int i = 0; i < 8; ++i) {
        char c = std::toupper(code[i]);
        size_t pos = table.find(c);
        if (pos == std::string::npos) {
            std::cerr << "Error: Invalid character '" << c << "' at position " << i << "\n";
            return false;
        }
        n[i] = static_cast<int>(pos);  // This is the actual nibble value
        std::cout << "  Char '" << c << "' → nibble value " << std::hex << n[i] << "\n";
    }

    // Decode address (8-letter format)
    int address_int = 0x8000 +
        (((n[3] & 7) << 12) |
         ((n[5] & 7) << 8)  |
         ((n[4] & 8) << 8)  |
         ((n[2] & 7) << 4)  |
         ((n[1] & 8) << 4)  |
         (n[4] & 7)         |
         (n[3] & 8));

    std::cout << "Decoded address = 0x" << std::hex << address_int << " (" << std::dec << address_int << ")\n";

    // Decode value (8-letter format)
    int data_int =
        ((n[1] & 7) << 4) |
        ((n[0] & 8) << 4) |
        (n[0] & 7)       |
        (n[5] & 8);

    std::cout << "Decoded value = 0x" << std::hex << data_int << "\n";

    // Decode compare value (8-letter format)
    int compare_int =
        ((n[7] & 7) << 4) |
        ((n[6] & 8) << 4) |
        (n[6] & 7)       |
        (n[5] & 8);

    std::cout << "Decoded compare = 0x" << std::hex << compare_int << "\n";

    // Validate and assign
    if (address_int >= 0x8000) {
        ggCode.address = static_cast<uint16_t>(address_int);
        ggCode.value = static_cast<uint8_t>(data_int);
        ggCode.compareValue = static_cast<uint8_t>(compare_int);
        std::cout << "8-letter Game Genie code decoded successfully\n";
        return true;
    }

    std::cerr << "Error: Decoded address is below 0x8000, invalid for PRG ROM patch\n";
    return false;
}

bool GameGenie::applyCode(const GameGenieCode& code) {
    if (code.isPoke()) return true;   // the emulator applies it (syncPokes)
    if (!nesEmulator || !nesEmulator->isROMLoaded()) {
        std::cerr << "Error: No ROM loaded, cannot apply Game Genie code" << std::endl;
        return false;
    }

    // Convert CPU address to ROM offset
    uint32_t romOffset = 0;
    if (!cpuAddressToROMOffset(code.address, romOffset)) {
        std::cerr << "Error: Cannot map address $" << std::hex << code.address 
                  << " to ROM offset" << std::dec << std::endl;
        return false;
    }

    // Get direct access to PRG ROM
    uint8_t* prgROM = getPRGROMPointer();
    if (!prgROM) {
        std::cerr << "Error: Cannot access PRG ROM data" << std::endl;
        return false;
    }

    // Store original value before patching (only if not already stored)
    GameGenieCode& mutableCode = const_cast<GameGenieCode&>(code);
    if (!mutableCode.originalValueStored) {
        mutableCode.originalValue = prgROM[romOffset];
        mutableCode.romOffset = romOffset;
        mutableCode.originalValueStored = true;
    }

    // Apply the patch if compare value matches (or no compare value)
    if (!code.hasCompare || prgROM[romOffset] == code.compareValue) {
        prgROM[romOffset] = code.value;
        
        std::cout << "Applied Game Genie patch: $" << std::hex << std::uppercase
                  << code.address << " = $" << std::setw(2) << std::setfill('0')
                  << (int)code.value << " (was $" << (int)mutableCode.originalValue 
                  << ")" << std::dec << std::endl;
        return true;
    } else {
        std::cerr << "Game Genie compare failed: expected $" << std::hex 
                  << (int)code.compareValue << " but found $" 
                  << (int)prgROM[romOffset] << std::dec << std::endl;
        return false;
    }
}



void GameGenie::restoreCode(const GameGenieCode& code) {
    if (code.isPoke()) return;        // nothing in the ROM to put back
    if (!nesEmulator || !nesEmulator->isROMLoaded()) {
        return;
    }

    // Only restore if we have a stored original value
    if (!code.originalValueStored) {
        std::cerr << "Warning: Cannot restore code " << code.originalCode 
                  << " - original value not stored" << std::endl;
        return;
    }

    uint8_t* prgROM = getPRGROMPointer();
    if (!prgROM) {
        return;
    }

    // Restore original value
    prgROM[code.romOffset] = code.originalValue;
    
    std::cout << "Restored original value: $" << std::hex << std::uppercase
              << code.address << " = $" << std::setw(2) << std::setfill('0')
              << (int)code.originalValue << std::dec << std::endl;
}

bool GameGenie::cpuAddressToROMOffset(uint16_t cpuAddress, uint32_t& romOffset) {
    if (cpuAddress < 0x8000) {
        return false; // Not in ROM area
    }

    uint8_t mapper = nesEmulator->getMapper();
    uint32_t prgSize = nesEmulator->getPRGSize();
    
    switch (mapper) {
    case 0: // NROM
        romOffset = cpuAddress - 0x8000;
        // Handle 16KB ROM mirroring
        if (prgSize == 0x4000) { // 16KB
            romOffset &= 0x3FFF;
        }
        return romOffset < prgSize;
        
    case 1: // MMC1
        // For Game Genie patching, we patch the ROM data directly
        // The banking system will handle runtime mapping
        romOffset = cpuAddress - 0x8000;
        // Ensure we're within ROM bounds
        if (prgSize == 0x4000) { // 16KB ROM
            romOffset &= 0x3FFF;
        } else if (prgSize == 0x8000) { // 32KB ROM
            romOffset &= 0x7FFF;
        }
        return romOffset < prgSize;
        
    case 2: // UxROM  
        // UxROM: $8000-$BFFF switchable, $C000-$FFFF fixed to last bank
        if (cpuAddress < 0xC000) {
            // Switchable area - patch at offset 0
            romOffset = cpuAddress - 0x8000;
        } else {
            // Fixed area - patch at the last 16KB of ROM
            romOffset = (prgSize - 0x4000) + (cpuAddress - 0xC000);
        }
        return romOffset < prgSize;
        
    case 3: // CNROM
        // CNROM has no PRG banking, just direct mapping
        romOffset = cpuAddress - 0x8000;
        return romOffset < prgSize;
        
    case 4: // MMC3
        // MMC3: Complex 8KB banking, but for Game Genie we patch ROM directly
        romOffset = cpuAddress - 0x8000;
        return romOffset < prgSize;
        
    case 66: // GxROM
        // GxROM: 32KB PRG banking, but patch ROM directly
        romOffset = cpuAddress - 0x8000;
        return romOffset < prgSize;
        
    case 40: // Mapper 40 (SMB2j hack)
        // Mapper 40: $8000-$9FFF switchable, rest fixed
        if (cpuAddress < 0xA000) {
            // Switchable 8KB bank - patch at ROM start
            romOffset = cpuAddress - 0x8000;
        } else {
            // Fixed banks - calculate offset from end of ROM
            uint8_t totalBanks = prgSize / 0x2000; // 8KB banks
            if (cpuAddress < 0xC000) {
                // $A000-$BFFF: second-to-last bank
                romOffset = ((totalBanks - 2) * 0x2000) + (cpuAddress - 0xA000);
            } else {
                // $C000-$FFFF: last bank
                romOffset = ((totalBanks - 1) * 0x2000) + (cpuAddress - 0xC000);
            }
        }
        return romOffset < prgSize;
        
    default:
        // For unknown mappers, try simple direct mapping
        romOffset = cpuAddress - 0x8000;
        // Apply mirroring for small ROMs
        if (prgSize == 0x4000) {
            romOffset &= 0x3FFF;
        }
        return romOffset < prgSize;
    }
}

uint8_t* GameGenie::getPRGROMPointer() {
    if (!nesEmulator) {
        return nullptr;
    }
    return nesEmulator->getPRGROM();
}

void GameGenie::reapplyAllCodes() {
    std::cout << "Reapplying all Game Genie codes..." << std::endl;
    for (const auto& code : codes) {
        if (code.enabled) {
            applyCode(code);
        }
    }
    syncPokes();
}

bool GameGenie::loadCodesFromFile(const std::string& filename) {
    std::ifstream file(filename, std::ios::binary);
    if (!file.is_open()) {
        std::cerr << "Error: Cannot open Game Genie codes file: " << filename << std::endl;
        return false;
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string contents = buffer.str();
    file.close();

    // A Nestopia cheat file (.xml): import it
    int imported = importNestopiaXMLText(contents);
    if (imported >= 0) {
        std::cout << "Imported " << imported << " Nestopia cheats from " << filename << std::endl;
        return imported > 0;
    }

    std::istringstream lines(contents);
    std::string line;
    int codesLoaded = 0;
    
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        
        // Skip empty lines and comments
        if (line.empty() || line[0] == '#' || line[0] == ';') {
            continue;
        }

        // "-CODE": saved switched off
        bool enabled = true;
        size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos && line[first] == '-') {
            enabled = false;
            line.erase(0, first + 1);
        }
        
        // Parse line format: "CODE:Description"
        std::string code = line, description = "Loaded from file";
        size_t colonPos = line.find(':');
        if (colonPos != std::string::npos) {
            code = line.substr(0, colonPos);
            description = line.substr(colonPos + 1);
        }
        // Trim whitespace
        code.erase(0, code.find_first_not_of(" \t"));
        code.erase(code.find_last_not_of(" \t") + 1);
        description.erase(0, description.find_first_not_of(" \t"));
        description.erase(description.find_last_not_of(" \t") + 1);
        if (code.empty()) continue;

        if (addCode(code, description, enabled)) {
            codesLoaded++;
        }
    }
    
    std::cout << "Loaded " << codesLoaded << " Game Genie codes from " << filename << std::endl;
    return codesLoaded > 0;
}

bool GameGenie::saveCodesToFile(const std::string& filename) const {
    std::ofstream file(filename);
    if (!file.is_open()) {
        std::cerr << "Error: Cannot create Game Genie codes file: " << filename << std::endl;
        return false;
    }
    
    file << "# Game Genie Codes\n";
    file << "# Format: CODE:Description\n";
    file << "# CODE: 6 or 8 Game Genie letters, or AAAA=VV / AAAA?CC=VV (hex address,\n";
    file << "# value, compare). A '-' before the code: switched off.\n";
    file << "#\n";
    
    for (const auto& code : codes) {
        file << (code.enabled ? "" : "-") << code.originalCode << ":" << code.description << "\n";
    }
    
    file.close();
    
    std::cout << "Saved " << codes.size() << " Game Genie codes to " << filename << std::endl;
    return true;
}

GameGenie::CodeInfo GameGenie::getCodeInfo(size_t index) const {
    CodeInfo info;
    if (index < codes.size()) {
        const auto& code = codes[index];
        info.code = code.originalCode;
        info.description = code.description;
        info.enabled = code.enabled;
        info.address = code.address;
        info.value = code.value;
        info.hasCompare = code.hasCompare;
        info.compareValue = code.compareValue;
    }
    return info;
}

bool GameGenie::toggleCode(size_t index) {
    if (index >= codes.size()) return false;
    
    codes[index].enabled = !codes[index].enabled;
    
    if (codes[index].enabled) {
        applyCode(codes[index]);
    } else {
        restoreCode(codes[index]);
    }
    syncPokes();
    
    return true;
}

bool GameGenie::removeCodeByIndex(size_t index) {
    if (index >= codes.size()) return false;
    
    if (codes[index].enabled) {
        restoreCode(codes[index]);
    }
    
    codes.erase(codes.begin() + index);
    syncPokes();
    return true;
}

bool GameGenie::isCodeEnabled(size_t index) const {
    if (index >= codes.size()) return false;
    return codes[index].enabled;
}

// ---------------------------------------------------------------------------
// Raw codes ("AAAA=VV", "AAAA?CC=VV")
// ---------------------------------------------------------------------------

namespace {

// Hex number at s[pos], '$' or "0x" allowed before it, at most maxDigits
bool readHex(const std::string& s, size_t& pos, int maxDigits, unsigned& out) {
    while (pos < s.size() && std::isspace((unsigned char)s[pos])) pos++;
    if (pos < s.size() && s[pos] == '$') pos++;
    else if (pos + 1 < s.size() && s[pos] == '0' && (s[pos + 1] == 'x' || s[pos + 1] == 'X')) pos += 2;
    int digits = 0;
    out = 0;
    while (pos < s.size() && std::isxdigit((unsigned char)s[pos])) {
        if (++digits > maxDigits) return false;
        char c = (char)std::toupper((unsigned char)s[pos++]);
        out = out * 16 + (unsigned)(c <= '9' ? c - '0' : c - 'A' + 10);
    }
    while (pos < s.size() && std::isspace((unsigned char)s[pos])) pos++;
    return digits > 0;
}

} // namespace

bool GameGenie::parseRawCode(const std::string& code, GameGenieCode& ggCode) {
    if (code.find('=') == std::string::npos) return false;
    size_t pos = 0;
    unsigned address = 0, value = 0, compare = 0;
    bool hasCompare = false;
    if (!readHex(code, pos, 4, address)) return false;
    if (pos < code.size() && code[pos] == '?') {
        pos++;
        if (!readHex(code, pos, 2, compare)) return false;
        hasCompare = true;
    }
    if (pos >= code.size() || code[pos] != '=') return false;
    pos++;
    if (!readHex(code, pos, 2, value) || pos != code.size()) return false;

    ggCode.raw = true;
    ggCode.address = (uint16_t)address;
    ggCode.value = (uint8_t)value;
    ggCode.hasCompare = hasCompare;
    ggCode.compareValue = (uint8_t)compare;
    return true;
}

std::string GameGenie::formatRawCode(uint16_t address, uint8_t value, bool hasCompare, uint8_t compare) {
    char buf[16];
    if (hasCompare) snprintf(buf, sizeof(buf), "%04X?%02X=%02X", address, compare, value);
    else snprintf(buf, sizeof(buf), "%04X=%02X", address, value);
    return buf;
}

void GameGenie::syncPokes() {
    if (!nesEmulator) return;
    std::vector<WarpNES::CheatPoke> pokes;
    for (const auto& code : codes) {
        if (!code.enabled || !code.isPoke()) continue;
        WarpNES::CheatPoke p;
        p.address = code.address;
        p.value = code.value;
        p.compare = code.compareValue;
        p.useCompare = code.hasCompare;
        pokes.push_back(p);
    }
    if (pokes.size() > (size_t)WarpNES::MAX_CHEAT_POKES)
        std::cerr << "Warning: only the first " << WarpNES::MAX_CHEAT_POKES
                  << " RAM cheats are used (" << pokes.size() << " are on)" << std::endl;
    nesEmulator->setCheatPokes(pokes.data(), (int)pokes.size());
}

// Pro Action Rocky: 8 hex digits, scrambled (as Nestopia decodes them)
std::string GameGenie::decodeProActionRocky(const std::string& code) {
    static const uint8_t shifts[31] = {
         3, 13, 14,  1,  6,  9,  5,  0,
        12,  7,  2,  8, 10, 11,  4, 19,
        21, 23, 22, 20, 17, 16, 18, 29,
        31, 24, 26, 25, 30, 27, 28
    };
    std::string hex;
    for (char c : code) {
        if (std::isxdigit((unsigned char)c)) hex += c;
        else if (!std::isspace((unsigned char)c) && c != '-') return "";
    }
    if (hex.size() != 8) return "";
    uint32_t input = (uint32_t)std::strtoul(hex.c_str(), nullptr, 16);
    uint32_t output = 0, key = 0xFCBDD274;
    for (int i = 30; i >= 0; i--, input <<= 1, key <<= 1) {
        if ((key ^ input) & 0x80000000u) {
            output |= 1u << shifts[i];
            key ^= 0xB8309722u;
        }
    }
    return formatRawCode((uint16_t)((output & 0x7FFF) | 0x8000),
                         (uint8_t)(output >> 24), true, (uint8_t)(output >> 16));
}

// ---------------------------------------------------------------------------
// Nestopia cheat files
// ---------------------------------------------------------------------------

namespace {

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) out += (char)cp;
    else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) {
        out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    } else {
        out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F));
        out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F));
    }
}

// The file as UTF-8 (Nestopia reads UTF-8 and UTF-16 files)
std::string toUtf8(const std::string& in) {
    const unsigned char* b = (const unsigned char*)in.data();
    size_t n = in.size();
    if (n >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) return in.substr(3);
    bool le = false, be = false;
    size_t start = 0;
    if (n >= 2 && b[0] == 0xFF && b[1] == 0xFE) { le = true; start = 2; }
    else if (n >= 2 && b[0] == 0xFE && b[1] == 0xFF) { be = true; start = 2; }
    else if (n >= 2 && b[0] == '<' && b[1] == 0) le = true;
    else if (n >= 2 && b[0] == 0 && b[1] == '<') be = true;
    if (!le && !be) return in;
    std::string out;
    for (size_t i = start; i + 1 < n; i += 2) {
        uint32_t u = le ? (b[i] | (b[i + 1] << 8)) : ((b[i] << 8) | b[i + 1]);
        if (u >= 0xD800 && u < 0xDC00 && i + 3 < n) {
            uint32_t lo = le ? (b[i + 2] | (b[i + 3] << 8)) : ((b[i + 2] << 8) | b[i + 3]);
            if (lo >= 0xDC00 && lo < 0xE000) {
                u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
                i += 2;
            }
        }
        appendUtf8(out, u);
    }
    return out;
}

std::string decodeEntities(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] != '&') { out += s[i]; continue; }
        size_t semi = s.find(';', i);
        if (semi == std::string::npos || semi - i > 10) { out += s[i]; continue; }
        std::string ent = s.substr(i + 1, semi - i - 1);
        if (ent == "amp") out += '&';
        else if (ent == "lt") out += '<';
        else if (ent == "gt") out += '>';
        else if (ent == "quot") out += '"';
        else if (ent == "apos") out += '\'';
        else if (ent.size() > 1 && ent[0] == '#') {
            uint32_t cp = (ent[1] == 'x' || ent[1] == 'X')
                ? (uint32_t)std::strtoul(ent.c_str() + 2, nullptr, 16)
                : (uint32_t)std::strtoul(ent.c_str() + 1, nullptr, 10);
            if (cp) appendUtf8(out, cp);
        } else { out += s[i]; continue; }
        i = semi;
    }
    return out;
}

// Spaces, tabs and line breaks run together into single spaces, none at the ends
std::string tidy(const std::string& s) {
    std::string out;
    bool space = false;
    for (char c : s) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { space = !out.empty(); continue; }
        if (space) { out += ' '; space = false; }
        out += c;
    }
    return out;
}

bool isNameEnd(char c) {
    return c == '>' || c == '/' || std::isspace((unsigned char)c);
}

// Text of the first <tag>...</tag> in xml[begin, end)
bool childText(const std::string& xml, size_t begin, size_t end, const std::string& tag, std::string& out) {
    std::string open = "<" + tag;
    size_t p = begin;
    while ((p = xml.find(open, p)) != std::string::npos && p < end) {
        size_t after = p + open.size();
        if (after < end && isNameEnd(xml[after])) break;
        p = after;
    }
    if (p == std::string::npos || p >= end) return false;
    size_t gt = xml.find('>', p);
    if (gt == std::string::npos || gt >= end) return false;
    if (xml[gt - 1] == '/') { out.clear(); return true; }   // <tag/>
    size_t close = xml.find("</" + tag, gt);
    if (close == std::string::npos || close > end) return false;
    std::string text = xml.substr(gt + 1, close - gt - 1);
    size_t cd = text.find("<![CDATA[");
    if (cd != std::string::npos) {
        size_t cdEnd = text.find("]]>", cd);
        out = text.substr(cd + 9, (cdEnd == std::string::npos ? text.size() : cdEnd) - cd - 9);
    } else {
        out = decodeEntities(text);
    }
    return true;
}

bool attribute(const std::string& startTag, const std::string& name, std::string& out) {
    size_t p = 0;
    while ((p = startTag.find(name, p)) != std::string::npos) {
        bool startOk = p > 0 && std::isspace((unsigned char)startTag[p - 1]);
        size_t q = p + name.size();
        while (q < startTag.size() && std::isspace((unsigned char)startTag[q])) q++;
        if (startOk && q < startTag.size() && startTag[q] == '=') {
            q++;
            while (q < startTag.size() && std::isspace((unsigned char)startTag[q])) q++;
            if (q < startTag.size() && (startTag[q] == '"' || startTag[q] == '\'')) {
                size_t e = startTag.find(startTag[q], q + 1);
                if (e == std::string::npos) return false;
                out = decodeEntities(startTag.substr(q + 1, e - q - 1));
                return true;
            }
        }
        p = q;
    }
    return false;
}

// Number as Nestopia writes them ("0x075A"); "$075A", "075A" and decimal too
bool parseNumber(const std::string& text, unsigned max, unsigned& out) {
    std::string s = tidy(text);
    if (s.empty()) return false;
    int base = 10;
    size_t i = 0;
    if (s[0] == '$') { base = 16; i = 1; }
    else if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; i = 2; }
    else {
        for (char c : s) if (std::isxdigit((unsigned char)c) && !std::isdigit((unsigned char)c)) base = 16;
    }
    if (i >= s.size()) return false;
    char* end = nullptr;
    unsigned long v = std::strtoul(s.c_str() + i, &end, base);
    if (*end != '\0' || v > max) return false;
    out = (unsigned)v;
    return true;
}

} // namespace

int GameGenie::importNestopiaXML(const std::string& filename, int* skipped) {
    std::ifstream file(filename, std::ios::binary);
    if (!file.is_open()) {
        std::cerr << "Error: Cannot open cheat file: " << filename << std::endl;
        return -1;
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    return importNestopiaXMLText(buffer.str(), skipped);
}

int GameGenie::importNestopiaXMLText(const std::string& contents, int* skipped) {
    if (skipped) *skipped = 0;
    std::string xml = toUtf8(contents);

    // Comments out of the way
    for (size_t c; (c = xml.find("<!--")) != std::string::npos; ) {
        size_t e = xml.find("-->", c);
        xml.erase(c, e == std::string::npos ? std::string::npos : e + 3 - c);
    }

    // Root element (after the <?xml ...?> declaration) must be <cheats>
    size_t p = 0;
    for (;;) {
        p = xml.find('<', p);
        if (p == std::string::npos) return -1;
        if (p + 1 < xml.size() && (xml[p + 1] == '?' || xml[p + 1] == '!')) { p++; continue; }
        break;
    }
    if (xml.compare(p, 7, "<cheats") != 0 || p + 7 >= xml.size() || !isNameEnd(xml[p + 7])) return -1;

    int imported = 0, bad = 0;
    p += 7;
    while ((p = xml.find("<cheat", p)) != std::string::npos) {
        size_t nameEnd = p + 6;
        if (nameEnd >= xml.size() || !isNameEnd(xml[nameEnd])) { p = nameEnd; continue; }
        size_t gt = xml.find('>', nameEnd);
        if (gt == std::string::npos) break;
        std::string startTag = xml.substr(p, gt - p);
        if (xml[gt - 1] == '/') { p = gt; continue; }   // <cheat/>: nothing in it
        size_t close = xml.find("</cheat>", gt);
        if (close == std::string::npos) break;
        size_t b = gt + 1, e = close;
        p = close + 8;

        std::string text, code;
        unsigned address = 0, value = 0, compare = 0;
        bool hasAddress = false, hasCompare = false, ok = true;

        // Nestopia uses <address> (with <value>, <compare>) when it is
        // there, otherwise <genie> or <rocky>
        if (childText(xml, b, e, "address", text)) {
            hasAddress = parseNumber(text, 0xFFFF, address);
            if (childText(xml, b, e, "value", text) && !parseNumber(text, 0xFF, value)) ok = false;
            if (childText(xml, b, e, "compare", text)) {
                if (parseNumber(text, 0xFF, compare)) hasCompare = true;
                else ok = false;
            }
            if (!hasAddress) ok = false;
        }

        std::string genie;
        if (childText(xml, b, e, "genie", genie)) {
            genie = cleanupCode(genie);
            GameGenieCode g;
            if (isValidCode(genie) && decodeCode(genie, g)) {
                // Exported files give both: keep the Game Genie spelling
                // when it is the same code
                if (!hasAddress || (ok && g.address == address && g.value == value &&
                                    g.hasCompare == hasCompare && (!hasCompare || g.compareValue == compare)))
                    code = genie;
            }
        }
        if (code.empty() && hasAddress && ok) {
            code = formatRawCode((uint16_t)address, (uint8_t)value, hasCompare, (uint8_t)compare);
        }
        if (code.empty() && !hasAddress && childText(xml, b, e, "rocky", text)) {
            code = decodeProActionRocky(text);
        }

        std::string description;
        if (childText(xml, b, e, "description", text)) description = tidy(text);

        std::string enabledAttr;
        bool enabled = !(attribute(startTag, "enabled", enabledAttr) && tidy(enabledAttr) == "0");

        if (!code.empty() && addCode(code, description, enabled)) imported++;
        else {
            bad++;
            std::cerr << "Skipped cheat: " << (description.empty() ? "(no description)" : description) << std::endl;
        }
    }
    if (skipped) *skipped = bad;
    return imported;
}
