/* expression.cpp
 * Cameron Peek
 * 12/07/26
 *
 *
 */

#include "expression.hpp"
#include <iostream>

std::vector<Token> tokenize(const std::string& input) {
    std::vector<Token> tokens;
    int i = 0;

    while (i<input.length()) {
        char c = input[i];

        // skip spaces
        if (std::isspace(c)) {
            i++;
        } else if (std::isdigit(c)) {
            int start = i;

            // walk string until we run out of numbers
            while (i < input.length() && std::isdigit(input[i])) {
                i++;
            }

            std::string number = input.substr(start, i-start);
            //std::cout << "parsed number: " << number << "\n";
            tokens.push_back({.type = TokenType::NUMBER, .value = number});
        } else if (std::isalpha(c)) {
            int start = i;

            // walk string again until we run out of letters
            while (i <input.length() && std::isalpha(input[i])) {
                i++;
            }

            std::string str = input.substr(start, i-start);
            //std::cout << "parsed string: " << str << "\n";
            tokens.push_back({.type = TokenType::SYMBOL, .value = str});
        } else {
            // anything else is an operator of some sort
            //std::cout << "parsed op: " << c << "\n";
            Token token = {.value = std::string{c}};
            if (c == '(') {
                token.type = TokenType::LPAR;
            } else if (c == ')') {
                token.type = TokenType::RPAR;
            } else if (c == '+') {
                token.type = TokenType::PLUS;
            } else if (c == '-') {
                token.type = TokenType::MINUS;
            } else if (c == '*') {
                token.type = TokenType::MUL;
            } else if (c == '/') {
                token.type = TokenType::DIV;
            }

            tokens.push_back(token);
            i++;
        }
    }
    tokens.push_back({.type = TokenType::END});

    return tokens;
}

/*
 * Grammar for expressions
 *
 * expression -> term { ( "+" | "-") term }
 * term -> factor { ("*" | "/") factor }
 * factor -> NUMBER | SYMBOL | "*" | "(" expression ")"
 *
 * every grammar production gets its own function
 */

std::unique_ptr<ExprNode> parseExpression(TokenStream& stream) {
    // valid expressions ALWAYS include at least one term
    // if there's anything following, this first term is the left
    // side of the expression
    auto left = parseTerm(stream);

    // if there's an operator following our first term
    while (stream.peek().type == TokenType::PLUS || stream.peek().type == TokenType::MINUS) {

        // eat it's token to advance the stream
        auto op = stream.consume();

        // deal with the right side, also always a term
        auto right = parseTerm(stream);

        // create the node
        auto node = std::make_unique<ExprNode>();
        node->type = NodeType::OPERATOR;
        node->value = op.value;
        node->left = std::move(left);
        node->right = std::move(right);

        left = std::move(node);
    }

    return left;
}

// basically the same as parseExpression but for mul and div lol
std::unique_ptr<ExprNode> parseTerm(TokenStream& stream) {
    auto left = parseFactor(stream);

    while (stream.peek().type == TokenType::MUL || stream.peek().type == TokenType::DIV) {
        auto op = stream.consume();
        auto right = parseFactor(stream);

        auto node = std::make_unique<ExprNode>();
        node->type = NodeType::OPERATOR;
        node->value = op.value;
        node->left = std::move(left);
        node->right = std::move(right);

        left = std::move(node);
    }

    return left;
}

std::unique_ptr<ExprNode> parseFactor(TokenStream& stream) {
    // handle special cases first
    // expression in parens
    if (stream.matches(TokenType::LPAR)) {
        auto expr= parseExpression(stream);
        if (!stream.matches(TokenType::RPAR)) {
            throw std::runtime_error("Expected closing parentheses");
        }
        return expr;
    }

    // SIC/XE location macro
    if (stream.matches(TokenType::MUL)) {
        auto node = std::make_unique<ExprNode>();
        node->type = NodeType::LOCATION;
        node->value = "*";
        return node;
    }

    // anything else is a NUMBER or SYMBOL
    if (stream.peek().type == TokenType::NUMBER) {
        auto token = stream.consume();
        auto node = std::make_unique<ExprNode>();
        node->type = NodeType::NUMBER;
        node->value = token.value;
        return node;
    }

    if (stream.peek().type == TokenType::SYMBOL) {
        auto token = stream.consume();
        auto node = std::make_unique<ExprNode>();
        node->type = NodeType::SYMBOL;
        node->value = token.value;
        return node;
    }


    throw std::runtime_error("Invalid symbol");
}

EvalResult combineTerms(EvalResult lh, const EvalResult &rh, int sign) {
    lh.value += sign * rh.value;
    lh.relocationBalance += sign * rh.relocationBalance;

    for (auto term : rh.externalTerms) {
        term.coeff *= sign;
        lh.externalTerms.push_back(std::move(term));
    }

    return lh;
}

EvalResult evaluate(const ExprNode& node, const SymbolResolver& resolve, int location) {
    // handle non-operator cases
    switch (node.type) {
    case NodeType::NUMBER:
        return {.value = std::stoi(node.value), .relocationBalance = 0};
    case NodeType::SYMBOL:
        return resolve(node.value);
    case NodeType::LOCATION:
        return {.value = location, .relocationBalance = 1};
    case NodeType::OPERATOR:
        break;
    }

    // at this point, our node is some sort of operator, so eval both sides of it
    EvalResult left = evaluate(*node.left, resolve, location);
    EvalResult right = evaluate(*node.right, resolve, location);

    // now we have both sides fully evaluated, we just do the math
    char op = node.value.at(0);
    if (op == '+') {
        return combineTerms(std::move(left), right, 1);
    }
    if (op == '-') {
        return combineTerms(std::move(left), right, -1);
    }
    if (op == '*') {
        // multiplication and division are strictly absolute
        // so if we're working with relatives, freak out
        bool bal = (left.relocationBalance != 0 || right.relocationBalance != 0 || !left.externalTerms.empty() || !right.externalTerms.empty());
        if (bal) {
            throw std::runtime_error("Invalid relocation balance");
        }
        return {
            .value = left.value * right.value,
            .relocationBalance = 0
        };
    }
    if (op == '/') {
        // check for div by zero
        if (right.value == 0) {
            throw std::runtime_error("Division by zero in evaluation");
        }
        bool bal = (left.relocationBalance != 0 || right.relocationBalance != 0);
        if (bal) {
            throw std::runtime_error("Invalid relocation balance");
        }
        return {
            .value = left.value / right.value,
            .relocationBalance = 0
        };
    }

    throw std::runtime_error("Invalid operator in evaluation");
}