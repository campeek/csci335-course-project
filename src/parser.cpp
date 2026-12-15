/* parser.cpp
 * Cameron Peek
 * 9/13/26
 *
 **/

#include "parser.hpp"
#include "expression.hpp"
#include "AssemblerException.hpp"

#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <ranges>
#include <vector>
#include <algorithm>

std::vector<SourceLine> lines;

Program curProgram;

std::unordered_map<std::string, OpCode> optab = {
    {"ADD",     {0x18, 3}},
    {"ADDF",    {0x58, 3}},
    {"ADDR",    {0x90, 2}},
    {"AND",     {0x40, 3}},
    {"CLEAR",   {0xB4, 2}},
    {"COMP",    {0x28, 3}},
    {"COMPF",   {0x88, 3}},
    {"COMPR",   {0xA0, 2}},
    {"DIV",     {0x24, 3}},
    {"DIVF",    {0x64, 3}},
    {"DIVR",    {0x9C, 2}},
    {"FIX",     {0xC4, 1}},
    {"FLOAT",   {0xC0, 1}},
    {"HIO",     {0xF4, 1}},
    {"J",       {0x3C, 3}},
    {"JEQ",     {0x30, 3}},
    {"JGT",     {0x34, 3}},
    {"JLT",     {0x38, 3}},
    {"JSUB",    {0x48, 3}},
    {"LDA",     {0x00, 3}},
    {"LDB",     {0x68, 3}},
    {"LDCH",    {0x50, 3}},
    {"LDF",     {0x70, 3}},
    {"LDL",     {0x08, 3}},
    {"LDS",     {0x6C, 3}},
    {"LDT",     {0x74, 3}},
    {"LDX",     {0x04, 3}},
    {"LPS",     {0xD0, 3}},
    {"MUL",     {0x20, 3}},
    {"MULF",    {0x60, 3}},
    {"MULR",    {0x98, 2}},
    {"NORM",    {0xC8, 1}},
    {"OR",      {0x44, 3}},
    {"RD",      {0xD8, 3}},
    {"RMO",     {0xAC, 2}},
    {"RSUB",    {0x4C, 3}},
    {"SHIFTL",  {0xA4, 2}},
    {"SHIFTR",  {0xA8, 2}},
    {"SIO",     {0xF0, 1}},
    {"SSK",     {0xEC, 3}},
    {"STA",     {0x0C, 3}},
    {"STB",     {0x78, 3}},
    {"STCH",    {0x54, 3}},
    {"STF",     {0x80, 3}},
    {"STI",     {0xD4, 3}},
    {"STL",     {0x14, 3}},
    {"STS",     {0x7C, 3}},
    {"STSW",    {0xE8, 3}},
    {"STT",     {0x84, 3}},
    {"STX",     {0x10, 3}},
    {"SUB",     {0x1C, 3}},
    {"SUBF",    {0x5C, 3}},
    {"SUBR",    {0x94, 2}},
    {"SVC",     {0xB0, 2}},
    {"TD",      {0xE0, 3}},
    {"TIO",     {0xF8, 1}},
    {"TIX",     {0x2C, 3}},
    {"TIXR",    {0xB8, 2}},
    {"WD",      {0xDC, 3}},
};

EvalResult evalExpression(std::string operand, ControlSection &curSection,
                          ProgramBlock &curBlock) {
    std::vector<Token> tokens = tokenize(operand);
    TokenStream stream{.tokens = tokens};

    auto tree = parseExpression(stream);

    // cook up our resolver lambda
    // all this does is find a symbol in our symtab
    SymbolResolver resolve = [&](const std::string &name) -> EvalResult {
        auto it = curSection.symtab.find(name);

        if (it == curSection.symtab.end()) {
            throw std::runtime_error("Undefined symbol: " + name);
        }

        const auto &symbol = it->second;

        return {.value = symbol.value,
                .relocationBalance = symbol.relative ? 1 : 0};
    };

    auto result = evaluate(*tree, resolve, curBlock.locctr);

    if (result.relocationBalance > 1 || result.relocationBalance < 0)
        throw std::runtime_error("Illegal relative expression");
    return result;
}
void parseLine(std::string line) {

    if (line.find_first_not_of(" \t\r\n") == std::string::npos) return;

    curProgram.lines++;
    if (line.at(0) == '.')
        return;
    // if line doesn't have a label, it has to start with a space
    bool hasLabel = !line.empty() && !std::isspace(static_cast<unsigned char>(line[0]));
    std::istringstream iss(line);

    // create a new SourceLine
    // we'll figure out who it belongs to later
    SourceLine thisLine;

    std::string label;
    std::string mnem;
    std::string operand;
    OpCode opcode;

    // grab label if it exists
    if(hasLabel) {
        iss >> label >> mnem >> operand;
    } else {
        iss >> mnem >> operand;
    }

    // we need the current programblock we're working with
    ControlSection& curSection = curProgram.controlSections[curProgram.currentSection];
    ProgramBlock& curBlock = curSection.blocks[curSection.currentBlock];

    // get the line's address from our current block's locctr
    thisLine.address = curBlock.locctr;
    thisLine.raw = line;
    thisLine.label = label;
    thisLine.mnemonic = mnem;
    thisLine.operand = operand;
    thisLine.lineNumber = curProgram.lines;

    if(hasLabel){
        // new CSECT name can't end up in old CSECT symtab, that would be dumb
        // EQU needs to be parsed before we can work with it
        if (mnem != "CSECT" && mnem != "EQU")
            curSection.symtab[label] = {.value = curBlock.locctr, .relative = true, .blockName = curSection.currentBlock};
    }

    if(mnem == "START"){
        if (curProgram.started)
            throw std::runtime_error("Duplicate START directive");

        if (!hasLabel)
            throw std::runtime_error("START requires program name");

        int origin = std::stoi(operand, nullptr, 16);

        if (origin < 0 || origin > 0xfffff)
            throw std::runtime_error("Invalid START address");

        curProgram.controlSections.clear();

        ControlSection& defaultSect = curProgram.controlSections[label];
        defaultSect.origin = origin;
        defaultSect.currentBlock = "DEFAULT";
        defaultSect.blocks.try_emplace("DEFAULT");

        curProgram.currentSection = label;

        //curSection = curProgram.controlSections[curProgram.currentSection];
        //curBlock = curSection.blocks[curSection.currentBlock];

        curProgram.started = true;
    } else if (mnem == "WORD"){ // word literal - 3 bytes 
        curBlock.locctr += 3;
        curBlock.length = std::max(curBlock.length, curBlock.locctr);
    } else if(mnem == "RESW"){ // reserve word - 3 bytes * operand (num words) 
        curBlock.locctr += 3*std::stoi(operand, nullptr, 16);
        curBlock.length = std::max(curBlock.length, curBlock.locctr);
    } else if(mnem == "RESB"){ // reserve byte - operand
        curBlock.locctr += std::stoi(operand);
        curBlock.length = std::max(curBlock.length, curBlock.locctr);
    } else if(mnem == "BYTE"){ // byte literal  - however long op is, but in bytes
        curBlock.locctr += byteLength(operand);
        curBlock.length = std::max(curBlock.length, curBlock.locctr);
    } else if(mnem == "BASE"){ // tell assembler what's in B reg, useless to us rn
        // :)
    } else if(mnem == "NOBASE"){ // stop using base addressing, also useless rn
        // :(
    } else if(mnem == "END"){ // just store the operand for pass 2 to deal with
        thisLine.operand = operand;
        dumpLiterals(curProgram);
    } else if(mnem == "EQU") { // constant def
        EvalResult result = evalExpression(operand, curSection, curBlock);
        curSection.symtab[label] = {.value = result.value, .relative = result.relocationBalance != 0, .blockName = curSection.currentBlock};
    } else if (mnem == "ORG") {
        if (operand.empty()) {
            if (!curBlock.savedLocctr.has_value()) {
                throw AssemblerException("No previous ORG address", thisLine.lineNumber);
            }

            curBlock.locctr = curBlock.savedLocctr.value();
            curBlock.savedLocctr.reset();
        } else {
            EvalResult result = evalExpression(operand, curSection, curBlock);

            if (result.value < 0 || result.value > 0xFFFFF) {
                throw AssemblerException("Invalid ORG address", thisLine.lineNumber);
            }

            curBlock.savedLocctr = curBlock.locctr;
            curBlock.locctr = result.value;
        }
    }else if(mnem == "LTORG"){
        dumpLiterals(curProgram);
    } else if (mnem == "USE") {
        // USE with no operand returns to default block
        // check if operand is empty
        std::string blockName = operand.empty() ? "DEFAULT" : operand;

        // try_emplace doesn't overwrite so this doesn't create a new block if
        // it already exists
        auto [itr, inserted] = curSection.blocks.try_emplace(blockName);
        if (inserted) {
            // if it's new, we need to set the index
            itr->second.index = curSection.blocks.size() - 1;
        }
        curSection.currentBlock = blockName;
    } else if (mnem == "CSECT") {
        // really similar to USE with just a bit more work

        // when we switch blocks, we need to dump out literals
        dumpLiterals(curProgram);

        std::cerr << "creating csect " << label << "\n";
        std::cerr << "current csect " << curProgram.currentSection << "\n";

        for (const auto& [name, section] : curProgram.controlSections) {
            std::cerr << "existing csect " << name << "\n";
        }

        auto [itr, inserted] = curProgram.controlSections.try_emplace(label);

        if (inserted) {
            ControlSection& section = itr->second;
            section.currentBlock = "DEFAULT";
            section.blocks.try_emplace("DEFAULT");

            curProgram.currentSection = label;
        } else {
            throw AssemblerException("Duplicate CSECT: [" + label + "]", thisLine.lineNumber);
        }
    } else if (mnem == "EXTDEF") {
        for (const std::string& name : split(operand, ',')) {
            curSection.extdefs.push_back(name);
        }
    } else if (mnem == "EXTREF") {
        for (const std::string& name : split(operand, ',')) {
            curSection.extrefs.push_back(name);
        }
    } else {
        // check for leading + for format 4
        bool extended = !mnem.empty() && mnem[0] == '+';
        if(extended) mnem.erase(0,1); // cut off the + cuz it'll mess up the lookup
        
        bool literal = !operand.empty() && operand[0] == '=';
        if(literal){
            // TODO: check for duplicates here
            auto newLit = Literal{};
            newLit.blockName = curSection.currentBlock;
            parseLiteral(newLit, operand);
            curSection.littab[operand] = newLit;
        }

        // grab opcode from map
        if(optab.contains(mnem)){
            opcode = optab.at(mnem);
        } else {
            throw std::runtime_error("Unknown instruction: " + mnem);
        }

        // generate SourceLine struct
        thisLine.opcode = opcode;

        int format = opcode.format;
        if(extended) format++; // format 4 takes 4 bytes
        
        // thrugh incredible provenance, the format number is also the length of the instruction.
        curBlock.locctr += format;
        curBlock.length = std::max(curBlock.length, curBlock.locctr);
    }

    std::cout << "parsed line -> ";
    if(hasLabel) {
        std::cout << "label: " << label;
    } else {
        std::cout << "label:    ";
    }

    std::cout << " mnem: " << mnem << " operand: " << operand << " opcode: " << opcode << " address: 0x" << std::hex << std::uppercase << thisLine.address << std::dec << "\n";
    curBlock.lines.push_back(thisLine);
}

Program readAsm(const std::vector<std::string>& sourceLines){
    for (const std::string& line : sourceLines) {
        parseLine(line);
    }

    ControlSection& curSection = curProgram.controlSections[curProgram.currentSection];

    for (auto& [name, section] : curProgram.controlSections) {
        finalizeBlocks(section);

        for (auto&[value, symbol] : section.symtab) {
            resolveSymbol(section, symbol);
        }

        for (auto& [name, block] : section.blocks) {
            resolveLines(block);
        }
    }

    std::cout << "generated symtable:\n";
    for(const auto& [sym, addr] : curSection.symtab){
        std::cout << sym << " : 0x" << std::hex << std::uppercase << addr.value << std::dec << " relative: " << addr.relative << "\n";
    }

    return curProgram;
}

int byteLength(std::string op){
    // BYTE reserves a byte literal
    // we need to know what kind and how big it is

    // pull type from first char of string
    // ditch the ' and return what's left for byte size
    char type = op[0];

    //std::cout << "finding length of " << op << "\n";
    if(type == 'C'){
        return op.length() - 3;
    } else if (type == 'X'){
        // each pair of hex digits is 1 byte
        // X can't be half byte. validate.
        int bytes = op.length() - 3;
        if(bytes % 2 == 0){
            return (op.length() - 3) / 2;
        } else {
            //TODO: start flipping the fuck out
            return 0;
        }
    } else {
        //TODO: error handling
        return 0;
    }
}
static void parseLiteral(Literal& lit, const std::string operand) {
    if (operand[2] == '\'') {
        if (operand.back() == '\'') {
            lit.value = operand.substr(3, operand.length()-4);
            lit.length = byteLength(operand.substr(1, operand.length()-1));
        }
    }
}

void dumpLiterals(Program &program) {
    ControlSection& curSection = program.controlSections[program.currentSection];
    ProgramBlock& curBlock = curSection.blocks[curSection.currentBlock];


    for (auto &lit: curSection.littab | std::views::values) {
        if(!lit.dumped) {
            lit.address = curBlock.locctr;
            lit.dumped = true;

            curBlock.locctr += lit.length;
            curBlock.length = std::max(curBlock.length, curBlock.locctr);

            std::cout << "emitted literal at addr: " << resolveLiteral(curSection, lit) << " offset: " << lit.address << " with len: " << lit.length << "\n";
        }
    }
}

void finalizeBlocks(ControlSection& section){

    // since we only need the order to assign addresses
    // the map doesn't actually care
    // so we can just make a temp ordered array to handle addrs
    std::vector<ProgramBlock*> orderedBlocks;

    for (auto &block : section.blocks | std::views::values) {
        orderedBlocks.push_back(&block);
    }

    std::ranges::sort(orderedBlocks, {}, &ProgramBlock::index);

    int address = 0;

    for (ProgramBlock* block : orderedBlocks) {
        block->startAddr = address;
        address += block->length;
    }

    section.length = address;
}

int resolveSymbol(const ControlSection& section, const Symbol& symbol) {
    std::cout << "resolving symbol in block " << symbol.blockName << " offset: " << symbol.value << " resolved addr: " << section.blocks.at(symbol.blockName).startAddr + symbol.value << "\n";
    if (!symbol.relative)
        return symbol.value;

    return section.blocks.at(symbol.blockName).startAddr + symbol.value;
}

int resolveLiteral(const ControlSection &section, const Literal &literal) {
    return section.blocks.at(literal.blockName).startAddr + literal.address;
}

void resolveLines(ProgramBlock& block) {

    for (SourceLine& line : block.lines) {
        std::cout << line.lineNumber << "\t" << line.raw << "\t" << "addr: " << line.address << "\n";
    }

    for (SourceLine& line : block.lines) {
        //std::cout << "resolving line " << line.lineNumber << " address: " << line.address << " block: " << block.index << "\n";
        line.address = block.startAddr + line.address;
    }
}

std::vector<std::string> split(const std::string& str, char sep) {
    std::vector<std::string> strings;
    if (str.empty()) return strings;

    size_t lastIndex = 0;
    size_t place;

    while ((place = str.find(sep, lastIndex)) != std::string::npos) {
        strings.push_back(str.substr(lastIndex, place - lastIndex));
        lastIndex = place + 1;
    }

    strings.push_back(str.substr(lastIndex));

    return strings;
}
