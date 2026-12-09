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

struct EvalResult {
    int value;
    int relocationBalance;
};

using SymbolResolver = std::function<EvalResult(const std::string&)>;
