/* macro_processor.hpp
 *  Cameron Peek
 * 10/13/26
 *
 *
 */
#pragma once
#include <memory>
#include <string>

enum class NodeType {
    NUMBER,
    SYMBOL,
    OPERATOR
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

std::unique_ptr<ExprNode> parseExpression(const std::string& expr);