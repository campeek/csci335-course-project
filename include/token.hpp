//
// Created by cameron-peek on 12/8/26.
//

#pragma once

#include <string>

enum class TokenType {
    NUMBER,
    SYMBOL,
    PLUS,
    MINUS,
    MUL,
    DIV,
    LPAR,
    RPAR,
    END
};

struct Token {
    TokenType type;
    std::string value;
};