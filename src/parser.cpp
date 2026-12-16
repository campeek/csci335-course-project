/* parser.cpp
 * Cameron Peek
 * 9/13/26
 *
 **/

#include "parser.hpp"
#include "expression.hpp"
#include "AssemblerException.hpp"

#include <algorithm>
#include <cstdint>
#include <format>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <ranges>
#include <vector>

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

const std::unordered_map<std::string, int> regtab = {
    {"A",  0},
    {"X",  1},
    {"L",  2},
    {"B",  3},
    {"S",  4},
    {"T",  5},
    {"F",  6},
    {"PC", 8},
    {"SW", 9},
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


    size_t first = line.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return;

    curProgram.lines++;
    if (line[first] == '.')
        return;
    // if line doesn't have a label, it has to start with a space
    bool hasLabel = !line.empty() && !std::isspace(static_cast<unsigned char>(line[0]));
    std::istringstream iss(line);

    // create a new SourceLine
    // we'll figure out who it belongs to later
    SourceLine thisLine{};

    std::string label;
    std::string mnem;
    std::string operand;
    OpCode opcode;

    // grab label if it exists
    if(hasLabel) {
        iss >> label >> mnem;
    } else {
        iss >> mnem;
    }

    // skip white space
    iss >> std::ws;

    // only grab if it's not a comment
    if (iss.peek() != '.' && iss.peek() != EOF) {
        iss >> operand;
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

        curProgram.entrySection = label;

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
        curProgram.entrySymbol = operand;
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
        curBlock.lines.push_back(thisLine);
        dumpLiterals(curProgram);
        return;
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
            auto newLit = Literal{};
            newLit.blockName = curSection.currentBlock;
            parseLiteral(newLit, operand);
            //curSection.littab[operand] = newLit; bad turtle :<

            curSection.littab.try_emplace(operand, newLit);
        }

        // grab opcode from map
        if(optab.contains(mnem)){
            opcode = optab.at(mnem);
        } else {
            throw std::runtime_error("Unknown instruction: " + mnem);
        }

        if(extended) opcode.format++; // format 4 takes 4 bytes

        // generate SourceLine struct
        thisLine.opcode = opcode;

        // thrugh incredible provenance, the format number is also the length of the instruction.
        curBlock.locctr += opcode.format;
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

void generateObjCode(Program& program) {
    for (auto& [name, section] : program.controlSections) {
        assembleSection(section, name);
    }
}

std::vector<LineRef> getOrderedLines(ControlSection &section) {
    std::vector<LineRef> lines;

    // pass 2 needs source lines in order (BASE, NOBASE). who knows how they ended up after we parsed em
    for (ProgramBlock& block : section.blocks | std::views::values) {
        for (SourceLine& line : block.lines) {
            lines.push_back({&line, &block});
        }
    }

    std::ranges::stable_sort(lines, {}, [](const LineRef& ref) {
        return ref.line->lineNumber;
    });

    return lines;
}

void assembleSection(ControlSection& section, std::string sectionName) {
    std::optional<int> baseAddr;

    section.modifications.clear();
    for (auto [line, block] : getOrderedLines(section)) {
        int address = section.origin + block->startAddr + line->address;

        // FINALLY we can handle BASE
        if (line->mnemonic == "BASE") {
            ResolvedOperand target = resolveOperand(line->operand, section, address);

            if (!target.externalTerms.empty() || !target.relative)
                throw AssemblerException("BASE requires a local relative address", line->lineNumber);

            baseAddr = target.value;
            continue;
        }

        // if the optional is empty, we're not using BASE right now :)
        if (line->mnemonic == "NOBASE") {
            baseAddr.reset();
            continue;
        }

        if (line->mnemonic == "BYTE") {
            assembleByte(*line);
            continue;
        }

        if (line->mnemonic == "WORD") {
            assembleWord(*line, section, sectionName, address);
            continue;
        }

        if (line->opcode.format == 1) {
            assembleFormat1(*line);
        } else if (line->opcode.format == 2) {
            assembleFormat2(*line);
        } else if (line->opcode.format > 2){
            assembleFormat34(*line, section, sectionName, address, baseAddr);
        }
    }

    for (const auto& mod : section.modifications) {
        std::cout << std::format(
            "M^{:06X}^{:02X}^{}{}\n",
            mod.address,
            mod.length,
            mod.op,
            mod.symbol
        );
    }
}

//  ezpz
void assembleFormat1(SourceLine &line) {
    line.objectCode = {line.opcode.opcode};
}

void assembleFormat2(SourceLine &line) {
    auto operands = split(line.operand, ',');

    int r1 = 0;
    int r2 = 0;

    const std::string& mnem = line.mnemonic;


    std::cerr << "operands \n\t";
    for (auto op : operands) {
        std::cerr << " " << op;
    }
    std::cerr << "\n";

    if (mnem == "SVC") {
        r1 = std::stoi(operands.at(0));

        if (r1 < 0 || r1 > 15)
            throw AssemblerException("Invalid SVC number", line.lineNumber);
    } else if (mnem == "SHIFTL" || mnem == "SHIFTR") {
        r1 = regtab.at(operands.at(0));
        r2 = std::stoi(operands.at(1)) - 1;

        if (r2<0 || r2 > 15)
            throw AssemblerException("Invalid shift count", line.lineNumber);
    } else if (mnem == "CLEAR" || mnem == "TIXR") {
        r1 = regtab.at(operands.at(0));
    } else {
        r1 = regtab.at(operands.at(0));
        r2 = regtab.at(operands.at(1));
    }

    line.objectCode = {line.opcode.opcode, (r1<<4) | r2};
}

void addExternalModification(ControlSection& section, const ResolvedOperand& operand, int address, int length) {
    for (const auto& term : operand.externalTerms) {
        section.modifications.push_back({
        .address = address,
        .length = length,
        .op = term.coeff > 0 ? '+' : '-',
        .symbol = term.symbol});
    }
}

void assembleFormat34(SourceLine& line, ControlSection& section, std::string sectionName, int address, std::optional<int> baseAddress) {
    bool n = true;
    bool i = true;
    bool x = false;
    bool b = false;
    bool p = false;
    bool e = line.opcode.format == 4;

    int field = 0;

    std::string operand = line.operand;

    if (operand.starts_with('#')) { // immediate
        n = false;
        operand.erase(0,1);
    } else if (operand.starts_with('@')) { // indirect
        i = false;
        operand.erase(0,1);
    }

    if (operand.ends_with(",X")) { // indexed
        x = true;
        operand.resize(operand.size()-2); // chop off the X


        if (!n || !i)
            throw AssemblerException("Invalid indexed addressing", line.lineNumber);
    }

    if (line.mnemonic == "RSUB") {
        if (!operand.empty() || e || x || !n || !i) {
            throw AssemblerException("Invalid RSUB", line.lineNumber);
        }
        line.objectCode = {0x4F, 0x00, 0x00};
        return;
    }

    if (operand.empty()) {
        throw AssemblerException("Missing operand", line.lineNumber);
    }

    ResolvedOperand target = resolveOperand(operand, section, address);
    // format 4
    if (e) {
        field =  target.value;

        if (field < 0 || field > 0xfffff)
            throw AssemblerException("Operand exceeds 20 bits", line.lineNumber);

        if (target.relative) { // needs M record
            section.modifications.push_back({
            .address = address + 1,
            .length = 5,
            .op = '+',
            .symbol = sectionName});
        }

        addExternalModification(section, target, address, 5);

    } else {
        // format 3
        if (!target.externalTerms.empty())
            throw AssemblerException("External ref requires format 4", line.lineNumber);

        if (!target.relative) {
            // abs
            if (target.value < 0 || target.value > 0xfff)
                throw AssemblerException("Operand exceeds 12 bits", line.lineNumber);

            field = target.value;
        } else {
            // check pc-relative
            int displacement = target.value - (address+3);

            if (displacement >= -2048 && displacement <= 2047) {
                p = true;
                field = displacement & 0xfff;
            } else if (baseAddress.has_value()) {
                // base-relative
                displacement = target.value - baseAddress.value();

                if (displacement < 0 || displacement > 4095)
                    throw AssemblerException("Target out of range, use fmt 4", line.lineNumber);

                b = true;
                field = displacement;
            } else {
                throw AssemblerException("Target out of range, use fmt 4", line.lineNumber);
            }
        }
    }

    // pack it up
    int firstByte = (line.opcode.opcode & 0xFC) | (n<<1) | i;

    // xbpe
    int flags = (x<<3) | (b<<2) | (p<<1) | e;

    // make obj code
    if (e) {
        line.objectCode = {firstByte, (flags<<4) | ((field>>16) & 0xf), (field >> 8) & 0xff, field & 0xff};
    } else {
        line.objectCode = {firstByte, (flags << 4) | ((field >> 8) & 0xf), field & 0xff};
    }
}

void assembleByte(SourceLine &line) {
    line.objectCode = encodeByte(line.operand);
}

void assembleWord(SourceLine &line, ControlSection &section, std::string sectionName, int address) {
    ResolvedOperand target = resolveOperand(line.operand, section, address);

    if (target.value < -0x800000 || target.value > 0xfffffff)
        throw AssemblerException("WORD value exceeds 24 bits", line.lineNumber);

    uint32_t value = static_cast<uint32_t>(target.value) & 0xffffff;

    line.objectCode = {
        static_cast<int>((value >> 16) & 0xff),
        static_cast<int>((value >> 8) & 0xff),
        static_cast<int>(value&0xff)};

    if (target.relative) {
        section.modifications.push_back({
        .address = address,
        .length = 6,
        .op = '+',
        .symbol = sectionName});
    }

    addExternalModification(section, target, address, 6);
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

std::vector<int> encodeByte(const std::string &operand) {
    std::vector<int> bytes;

    if (operand.size() < 3 || operand[1] != '\'' || operand.back() != '\'')
        throw std::runtime_error("Invalid BYTE constant");

    std::string value = operand.substr(2, operand.size() - 3);

    if (operand[0] == 'C') {
        for (unsigned char c : value) {
            bytes.push_back(c);
        }
    }

    else if (operand[0] == 'X') {
        if (value.size() % 2 != 0) {
            throw std::runtime_error("Invalid hex constant length");
        }

        if (value.find_first_not_of("0123456789ABCDEFabcdef") != std::string::npos) {
            throw std::runtime_error("Invalid hex constant");
        }

        for (int i = 0; i<value.size(); i+=2) {
            bytes.push_back(std::stoi(value.substr(i,2), nullptr, 16));
        }
    } else {
        throw std::runtime_error("Invalid BYTE constant type");
    }

    return bytes;
}

static void parseLiteral(Literal& lit, const std::string operand) {
    if (operand[2] == '\'') {
        if (operand.back() == '\'') {
            lit.value = operand.substr(1);
            lit.length = byteLength(lit.value);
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

            // so pass 2 knows to allocate mem for literals
            // we make "fake" source lines :)))))
            SourceLine literalLine{};

            literalLine.lineNumber = curProgram.lines;
            literalLine.address = curBlock.locctr;
            literalLine.label = "*";

            literalLine.mnemonic = "BYTE";
            literalLine.operand = lit.value;

            curBlock.lines.push_back(std::move(literalLine));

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

ResolvedOperand resolveOperand(const std::string &operand, const ControlSection &section, int address) {

    // literals
    if (operand.starts_with('=')) {
        const Literal literal = section.littab.at(operand);

        return {.value = resolveLiteral(section, literal), .relative = true};
    }

    // local symbol
    if (section.symtab.contains(operand)) {
        const Symbol symbol = section.symtab.at(operand);

        return {.value = resolveSymbol(section, symbol), .relative = symbol.relative};
    }

    // new resolver so we can reuse the expression parser
    SymbolResolver resolver = [&](const std::string& name) -> EvalResult {
        auto itr = section.symtab.find(name);

        if (itr != section.symtab.end()) {
            const Symbol &symbol = itr->second;

            return {.value = resolveSymbol(section, symbol), .relocationBalance = symbol.relative? 1 : 0};
        }

        // extern
        if (std::ranges::find(section.extrefs, name) != section.extrefs.end()) {
            return {.value = 0, .relocationBalance = 0, .externalTerms = {{name, 1}}};
        }

        throw std::runtime_error("Undefined symbol: " + name);
    };

    auto tokens = tokenize(operand);
    TokenStream stream = {.tokens = tokens};
    auto tree = parseExpression(stream);

    auto result = evaluate(*tree, resolver, address);

    if (result.relocationBalance != 0 && result.relocationBalance != 1) {
        throw std::runtime_error("Invalid relative expr");
    }

    return {.value = result.value, .relative = result.relocationBalance==1, .externalTerms = std::move(result.externalTerms)};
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

std::string formatObjectCode(const std::vector<int> &bytes) {
    std::string result;

    for (int byte : bytes) {
        result += std::format("{:02X}", byte);
    }

    return result;
}

std::vector<std::string> generateModRecords(const ControlSection &section) {
    std::vector<std::string> records;

    for (const ModificationRecord& mod : section.modifications) {
        records.push_back(std::format(
            "M^{:06X}^{:02X}^{}{}",
            mod.address,
            mod.length,
            mod.op,
            mod.symbol
        ));
    }

    return records;
}

std::vector<std::string> generateObjectProgram(const Program &prog) {
    std::vector<std::string> records;

    for (const auto& [name, section] : prog.controlSections) {
        // H rec
        records.push_back(std::format(
        "H^{:<6}^{:06X}^{:06X}",
        name,
        section.origin,
        section.length
        ));

        // D rec
        if (!section.extdefs.empty()) {
            std::string record = "D";

            for (const auto& name: section.extdefs) {
                const Symbol sym = section.symtab.at(name);

                int address = resolveSymbol(section, sym);

                record += std::format(
                    "^{:<6}^{:06X}",
                    name,
                    address
                    );
            }
            records.push_back(record);
        }

        // R rec
        if (!section.extrefs.empty()) {
            std::string record = "R";

            for (const auto& name : section.extrefs) {
                record += std::format("^{:<6}", name);
            }
            records.push_back(record);
        }

        //T recs TODO : extract all this shit later
        std::vector<ObjectChunk> chunks;

        for (const auto& [name, block]: section.blocks) {
            for (const auto& line : block.lines) {
                if (line.objectCode.empty()) continue;

                chunks.push_back({
                .address = section.origin + block.startAddr + line.address,
                .bytes = &line.objectCode});
            }
        }

        std::ranges::sort(chunks, {}, &ObjectChunk::address);

        std::vector<std::string> tRecords;
        std::vector<int> buffer;

        int recordStart = 0;

        auto flush = [&]() {
            if (buffer.empty()) return;

            tRecords.push_back(std::format(
            "T^{:06X}^{:02X}^{}",
            recordStart,
                buffer.size(),
                formatObjectCode(buffer)));

            buffer.clear();
        };

        for (const auto& chunk : chunks) {
            int address = chunk.address;

            for (int byte: *chunk.bytes) {
                if (!buffer.empty() && (buffer.size() == 30 || address != recordStart + static_cast<int>(buffer.size()))) {
                    flush();
                }

                if (buffer.empty())
                    recordStart = address;

                buffer.push_back(byte);
                address++;
            }
        }

        flush();

        records.insert(records.end(),tRecords.begin(), tRecords.end());

        auto modRecords = generateModRecords(section);
        records.insert(records.end(), modRecords.begin(), modRecords.end());

        // E rec
        records.push_back(generateEndRecord(prog, name, section));
    }

    return records;
}

std::string generateEndRecord(const Program &program, const std::string &sectionName, const ControlSection &section) {
    if (sectionName != program.entrySection)
        return "E";

    int address = section.origin;

    if (!program.entrySymbol.empty()) {
        const auto& symbol =
            section.symtab.at(program.entrySymbol);

        address = resolveSymbol(section, symbol);
    }

    return std::format("E^{:06X}", address);
}