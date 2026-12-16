/* macro_processor.hpp
 * Cameron Peek
 * 10/13/26
 *
 *
 */
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "token.hpp"

#include <functional>

enum class NodeType {
    NUMBER,
    SYMBOL,
    OPERATOR,
    LOCATION
};



struct TokenStream {
  const std::vector<Token>& tokens;
    int pos = 0;

    const Token& peek() {
        return tokens.at(pos);
    }

    Token consume() {
        return tokens.at(pos++);
    }

    bool matches(TokenType type) {
        if (peek().type == type) {
            pos++;
            return true;
        }
        return false;
    }
};

struct ExprNode {
    NodeType type;
    std::string value;

    std::unique_ptr<ExprNode> left;
    std::unique_ptr<ExprNode> right;
};

struct ExternalTerm {
    std::string symbol;
    int coeff = 1;
};

struct EvalResult {
    int value;
    int relocationBalance;

    std::vector<ExternalTerm> externalTerms;
};

struct Macro {
    std::vector<std::string> parameters;
    std::vector<std::string> body;
};

struct MacroLine {
    std::string label;
    std::string mnem;
    std::string operand;
};

using MacroTable = std::unordered_map<std::string, Macro>;

std::vector<std::string> preprocess(const std::vector<std::string>& source);
std::string substituteParams(const std::string& line, const std::unordered_map<std::string, std::string>& arguments);
std::vector<std::string> expandMacro(const Macro& macroDef, const std::vector<std::string>& arguments);

void processLines(const std::vector<std::string>& lines, MacroTable& macros, std::vector<std::string>& output, int depth);

Macro collectMacro(const std::vector<std::string>& lines, int& index);

using SymbolResolver = std::function<EvalResult(const std::string&)>;
