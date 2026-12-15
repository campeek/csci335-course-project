/* AssemblerException.hpp
 * Cameron Peek
 * 12/14/26
 *
 *
 */

#pragma once
#include <stdexcept>
#include <string>

class AssemblerException : public std::runtime_error {
public:
    const int lineNumber;

    AssemblerException(const std::string& message, int lineNumber = -1)
        : std::runtime_error(message), lineNumber(lineNumber) {}
};
