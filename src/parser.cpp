/* parser.cpp
 * Cameron Peek
 * 9/13/26
 *
 **/

#include "parser.hpp"

#include "expression.hpp"

#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <ranges>
#include <vector>

std::vector<SourceLine> lines;

Program curProgram;

std::unordered_map<std::string, OpCode> optab = {
    {"LDA",     {0x00, 3}},
    {"LDX",     {0x04, 3}},
    {"LDS",     {0x6C, 3}},
    {"LDT",     {0x74, 3}},
    {"LDCH",    {0x50, 3}},
    {"STA",     {0x0C, 3}},
    {"STX",     {0x10, 3}},
    {"ADD",     {0x18, 3}},
    {"SUB",     {0x1C, 3}},
    {"COMP",    {0x28, 3}},
    {"COMPR",   {0xA0, 2}},
    {"J",       {0x3C, 3}},
    {"JEQ",     {0x30, 3}},
    {"JLT",     {0x38, 3}},
    {"JSUB",    {0x48, 3}},
    {"RSUB",    {0x4C, 3}},
    {"CLEAR",   {0xB4, 2}},
    {"TIXR",    {0xB8, 2}},
    {"ADDR",    {0x90, 2}},
    {"FIX",     {0xC4, 1}},
};

SourceLine parseLine(std::string line) {

    // all this function needs to care about is handling the incoming string
    // it doesnt modify anything "directly"

    // if line doesn't have a label, it has to start with a space
    bool hasLabel = !line.empty() && !std::isspace(static_cast<unsigned char>(line[0]));
    std::istringstream iss(line);

    // create a new SourceLine
    // we'll figure out who it belongs to later
    SourceLine thisLine;

    std::string label;
    std::string mnem;
    std::string operand;
    int addr;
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

    if(hasLabel){
        // new CSECT name can't end up in old CSECT symtab, that would be dumb
        // EQU needs to be parsed before we can work with it
        if (mnem != "CSECT" && mnem != "EQU")
            curSection.symtab[label] = {.value = curBlock.locctr, .relative = true};
    }

    if(mnem == "START"){
        if(curBlock.startAddr == 0){
            curBlock.startAddr = std::stoi(operand, nullptr, 16);
            curBlock.locctr = curBlock.startAddr;
        } else {
            //TODO: handle error here
        }
    } else if (mnem == "WORD"){ // word literal - 3 bytes 
        curBlock.locctr += 3;
    } else if(mnem == "RESW"){ // reserve word - 3 bytes * operand (num words) 
        curBlock.locctr += 3*std::stoi(operand, nullptr, 16);
    } else if(mnem == "RESB"){ // reserve byte - operand
        curBlock.locctr += std::stoi(operand);
    } else if(mnem == "BYTE"){ // byte literal  - however long op is, but in bytes
        curBlock.locctr += byteLength(operand);
    } else if(mnem == "BASE"){ // tell assembler what's in B reg, useless to us rn
        // :)
    } else if(mnem == "NOBASE"){ // stop using base addressing, also useless rn
        // :(
    } else if(mnem == "END"){ // just store the operand for pass 2 to deal with
        thisLine.operand = operand;
        dumpLiterals(curProgram);
    } else if(mnem == "EQU"){ // constant def
        std::vector<Token> tokens = tokenize(operand);
        TokenStream stream{.tokens = tokens};

        auto tree = parseExpression(stream);

        // cook up our resolver lambda
        // all this does is find a symbol in our symtab
        SymbolResolver resolve = [&](const std::string& name) -> EvalResult {
            auto it = curSection.symtab.find(name);

            if (it == curSection.symtab.end()) {
                throw std::runtime_error("Undefined symbol: " + name);
            }

            const auto& symbol = it->second;

            return {
                .value = symbol.value,
                .relocationBalance = symbol.relative ? 1:0
            };
        };

        auto result = evaluate(*tree, resolve, curBlock.locctr);

        if (result.relocationBalance > 1 || result.relocationBalance < 0)
            throw std::runtime_error("Illegal relative expression");

        curSection.symtab[label] = {.value = result.value, .relative = result.relocationBalance != 0};

    } else if(mnem == "LTORG"){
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

        auto [itr, inserted] = curProgram.controlSections.try_emplace(label);

        if (inserted) {
            ControlSection& section = itr->second;
            section.currentBlock = "DEFAULT";
            section.blocks.try_emplace("DEFAULT");

            curProgram.currentSection = label;
        } else {
            // TODO: duplicate CSECT, freak out
        }
    } else {
        // check for leading + for format 4
        bool extended = !mnem.empty() && mnem[0] == '+';
        if(extended) mnem.erase(0,1); // cut off the + cuz it'll mess up the lookup
        
        bool literal = !operand.empty() && operand[0] == '=';
        if(literal){
            // TODO: check for duplicates here
            auto newLit = Literal{};
            parseLiteral(newLit, operand);
            curSection.littab[operand] = newLit;
        }

        // grab opcode from map
        if(optab.contains(mnem)){
            opcode = optab.at(mnem);
        } else {
            //TODO: handle error better
            std::cout << "unknown instruction: " << mnem << "\n";
        }

        // generate SourceLine struct
        thisLine.opcode = opcode;

        int format = opcode.format;
        if(extended) format++; // format 4 takes 4 bytes
        
        // thrugh incredible provenance, the format number is also the length of the instruction.
        curBlock.locctr += format;
    }



    std::cout << "parsed line -> ";
    if(hasLabel) {
        std::cout << "label: " << label;
    } else {
        std::cout << "label:    ";
    }

    std::cout << " mnem: " << mnem << " operand: " << operand << " opcode: " << opcode << " address: 0x" << std::hex << std::uppercase << thisLine.address << std::dec << "\n";
    curBlock.lines.push_back(thisLine);
    return thisLine; 
}

Program readAsm(std::string fileName){
    std::ifstream file(fileName);

    if(!file.is_open()){
        std::cerr << "Couldn't open file\n";
        return Program{}; // heres a grenade i pulled the pin for you :))
    }

    std::string line;

    while(std::getline(file, line)){
        if(!line.empty() && line.back() == '\r'){
            line.pop_back();
        }
        parseLine(line);
    }

    ControlSection& curSection = curProgram.controlSections[curProgram.currentSection];
    std::cout << "generated symtable:\n";
    for(const auto& [sym, addr] : curSection.symtab){
        std::cout << sym << " : 0x" << std::hex << std::uppercase << addr.value << std::dec << " relative: " << addr.relative << "\n";
    }

    file.close();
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
        if(!hasAddress(lit)) {
            lit.address = curBlock.locctr;
            curBlock.locctr += lit.length;

            std::cout << "emitted literal at addr: " << lit.address << " with len: " << lit.length << "\n";
        }
    }
}
