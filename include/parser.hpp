#pragma once

/* parser.hpp
 * Cameron Peek
 * 9/12/26
 *
 **/

#include "gui.hpp"
#include "literal.hpp"
#include "opcode.hpp"
#include "program.hpp"
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

extern std::unordered_map<std::string, OpCode> optab;
//extern std::unordered_map<std::string, int> symtab;
//extern std::unordered_map<std::string, Literal> littab;

struct ObjectChunk {
    int address;
    const std::vector<int>* bytes;
};

int byteLength(std::string op);
void parseLine(std::string line);

void generateObjCode(Program& program);
std::vector<std::string> generateModRecords(const ControlSection& section);
std::vector<std::string> generateObjectProgram(const Program& prog);

std::string generateEndRecord(const Program& program, const std::string& sectionName, const ControlSection& section);

std::vector<LineRef> getOrderedLines(ControlSection& section);
void assembleSection(ControlSection& section, std::string sectionName);

void assembleFormat1(SourceLine& line);
void assembleFormat2(SourceLine& line);
void assembleFormat34(SourceLine& line, ControlSection& section, std::string sectionName, int address, std::optional<int> baseAddress);
void assembleByte(SourceLine& line);
void assembleWord(SourceLine& line, ControlSection& section, std::string sectionName, int address);

ResolvedOperand resolveOperand(const std::string& operand, const ControlSection& section, int address);

Program readAsm(const std::vector<std::string>& sourceLines);

static void parseLiteral(Literal& lit, std::string operand);
void dumpLiterals(Program& program);

void finalizeBlocks(ControlSection& section);
int resolveSymbol(const ControlSection& section, const Symbol& symbol);
int resolveLiteral(const ControlSection& section, const Literal& literal);
void resolveLines(ProgramBlock& block);

std::vector<int> encodeByte(const std::string& operand);

std::vector<std::string> split(const std::string& str, char sep);

std::string formatObjectCode(const std::vector<int>& bytes);

