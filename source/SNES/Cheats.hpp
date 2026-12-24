#ifndef SNES_CHEATS_HPP
#define SNES_CHEATS_HPP

/*
 * The SNES build's stand-in for GameGenie (Emulation/GameGenie.hpp), with
 * the methods the front end and its Game Genie dialog call. It keeps a code
 * list but doesn't decode anything yet: SNES Game Genie and Pro Action
 * Replay codes come later (both patch one byte at a 24-bit address).
 */

#include <cstddef>
#include <string>
#include <vector>

class WarpSNES;

class GameGenie
{
public:
    struct CodeInfo { std::string code; std::string description; };

    explicit GameGenie(WarpSNES*) {}

    bool addCode(const std::string&, const std::string& = "", bool = true) { return false; }
    void clearAllCodes() { codes.clear(); }
    bool loadCodesFromFile(const std::string&) { return false; }
    int importNestopiaXML(const std::string&, int* skipped = nullptr) { if (skipped) *skipped = 0; return 0; }
    bool saveCodesToFile(const std::string&) const { return true; }
    size_t getCodeCount() const { return codes.size(); }
    size_t getEnabledCodeCount() const { return 0; }
    CodeInfo getCodeInfo(size_t i) const { return i < codes.size() ? codes[i] : CodeInfo(); }
    bool removeCodeByIndex(size_t i) { if (i >= codes.size()) return false; codes.erase(codes.begin() + i); return true; }
    bool toggleCode(size_t) { return false; }
    bool isCodeEnabled(size_t) const { return false; }

private:
    std::vector<CodeInfo> codes;
};

#endif
