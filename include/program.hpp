#pragma once
/* program.hpp
*  Cameron Peek
*  9/22/16
*
*/

#include <vector>
#include <string>
#include <unordered_map>
#include <optional>
#include "literal.hpp"
#include "opcode.hpp"
#include "macro_processor.hpp"

#include <map>

struct SourceLine{
    int lineNumber;
    std::string raw;
    std::string label;

    OpCode opcode = {0, 0};
    std::string mnemonic;
    std::string operand;
    std::string comment;

    int address = 0;

    std::vector<int> objectCode;
};

struct ProgramBlock {
    int locctr = 0;
    int startAddr = 0;
    int index = 0;
    int length = 0;

    std::optional<int> savedLocctr;

    std::vector<SourceLine> lines;
};

struct Symbol {
    int value;
    bool relative;
    std::string blockName;
};

struct ModificationRecord {
    int address;
    int length; // <---- HALF BYTES HALF BYTES HALF BYTES HALF BYTES HALF BYTES
    char op = '+';

    std::string symbol;
};

struct ControlSection {
    std::map<std::string, ProgramBlock> blocks;
    std::unordered_map<std::string, Symbol> symtab;
    std::unordered_map<std::string, Literal> littab;

    int length = 0;
    int origin = 0;
    std::string currentBlock;

    std::vector<std::string> extdefs;
    std::vector<std::string> extrefs;

    std::vector<ModificationRecord> modifications;
};

struct LineRef {
    SourceLine* line;
    ProgramBlock* block;
};

struct ResolvedOperand {
    int value = 0;
    bool relative = false;

    std::vector<ExternalTerm> externalTerms;
};

struct Program{
    std::map<std::string, ControlSection> controlSections;
    std::string currentSection;

    int lines = 0;

    bool started = false;

    std::string entrySection;
    std::string entrySymbol;

    Program() {
        // create a default section/block

        // you could also do this in the constructors of the structs but
        // this keeps everything in the same area.

        ControlSection section{};
        currentSection = "NONAME";
        entrySection = "NONAME";
        section.currentBlock = "DEFAULT";
        section.blocks.emplace("DEFAULT", ProgramBlock{});

        controlSections.emplace("NONAME", std::move(section));
    }
};
