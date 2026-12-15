#pragma once

/* parser.hpp
 * Cameron Peek
 * 9/12/26
 *
 **/

#include "opcode.hpp"
#include "program.hpp"
#include "literal.hpp"
#include <vector>
#include <string>
#include <unordered_map>
#include <sstream>

extern std::unordered_map<std::string, OpCode> optab;
//extern std::unordered_map<std::string, int> symtab;
//extern std::unordered_map<std::string, Literal> littab;

int byteLength(std::string op);
void parseLine(std::string line);

Program readAsm(const std::vector<std::string>& sourceLines);

static void parseLiteral(Literal& lit, std::string operand);
void dumpLiterals(Program& program);

void finalizeBlocks(ControlSection& section);
int resolveSymbol(const ControlSection& section, const Symbol& symbol);
int resolveLiteral(const ControlSection& section, const Literal& literal);
void resolveLines(ProgramBlock& block);

std::vector<std::string> split(const std::string& str, char sep);

