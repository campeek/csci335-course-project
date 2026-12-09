/* expression.h
 * Cameron Peek
 * 12/07/26
 *
 *
 */

#pragma once

#include "macro_processor.hpp"
#include "token.hpp"

#include <memory>
#include <string>
#include <vector>



std::vector<Token> tokenize(const std::string& input);

std::unique_ptr<ExprNode> parseExpression(TokenStream& stream);
std::unique_ptr<ExprNode> parseTerm(TokenStream& stream);
std::unique_ptr<ExprNode> parseFactor(TokenStream& stream);

EvalResult evaluate(const ExprNode& node, const SymbolResolver& resolve, int location);