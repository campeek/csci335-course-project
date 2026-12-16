/* macro_processor.cpp
*  Cameron Peek
*  10/13/26
*
*
*/

#include "macro_processor.hpp"

#include "AssemblerException.hpp"
#include "parser.hpp"

#include <sstream>
#include <cctype>
#include <utility>

static MacroLine parseMacroLine(const std::string& raw) {
    MacroLine line;

    int first = raw.find_first_not_of(" \t\r\n");

    if (first == std::string::npos || raw[first] == '.') {
        return line;
    }

    std::istringstream iss(raw);

    if (first == 0) {
        iss >> line.label;
    }

    iss >> line.mnem;
    std::getline(iss, line.operand);


    bool quoted = false;

    for (size_t i = 0; i < line.operand.size(); i++) {
        char c = line.operand[i];

        if (c == '\'')
            quoted = !quoted;

        if (!quoted && c == '.' &&
            (i == 0 || std::isspace(
                static_cast<unsigned char>(line.operand[i - 1])
            ))) {
            line.operand.erase(i);
            break;
            }
    }

    // trim operand whitespace
    size_t start = line.operand.find_first_not_of(" \t\r\n");

    if (start == std::string::npos) {
        line.operand.clear();
    } else {
        size_t end = line.operand.find_last_not_of(" \t\r\n");
        line.operand = line.operand.substr(start, end - start + 1);
    }

    return line;
}

Macro collectMacro(const std::vector<std::string> &lines, int& index) {
    Macro def;

    auto header = parseMacroLine(lines[index]);

    if (!header.operand.empty()) {
        def.parameters = split(header.operand, ',');
    }

    int depth = 1;

    while (++index < lines.size()) {
        auto line = parseMacroLine(lines[index]);

        if (line.mnem == "MACRO")
            depth++;

        if (line.mnem == "MEND")
            depth--;

        if (depth == 0)
            return def;

        def.body.push_back(lines[index]);
    }

    throw AssemblerException("Unterminated macro");
}

std::string substituteParams(
    const std::string &line,
    const std::unordered_map<std::string, std::string> &arguments) {
    std::string result;

    int i = 0;
    while (i < line.size()) {
        if (line[i] != '&') {
            result += line[i++];
            continue;
        }

        int start = i++;

        while (i < line.size() && (std::isalnum(line[i]) || line[i] == '_')) {
            i++;
        }

        std::string parameter = line.substr(start, i-start);

        auto itr = arguments.find(parameter);

        if (itr != arguments.end())
            result += itr->second;
        else
            result += parameter;
    }

    return result;
}

std::vector<std::string> expandMacro(
    const Macro& definition,
    const std::vector<std::string>& arguments
) {
    if (arguments.size() != definition.parameters.size()) {
        throw AssemblerException("Invalid macro argument count");
    }

    std::unordered_map<std::string, std::string> argtab;

    for (size_t i = 0; i < arguments.size(); i++) {
        argtab[definition.parameters[i]] = arguments[i];
    }

    std::vector<std::string> expanded;

    for (const auto& line : definition.body) {
        expanded.push_back(
            substituteParams(line, argtab)
        );
    }

    return expanded;
}

void processLines(const std::vector<std::string>& lines, MacroTable& macros, std::vector<std::string>& output, int depth = 0) {
    if (depth > 64) {
        throw AssemblerException(
            "Maximum macro expansion depth exceeded"
        );
    }

    for (int i = 0; i < lines.size(); i++) {
        auto line = parseMacroLine(lines[i]);

        if (line.mnem == "MACRO") {
            auto definition = collectMacro(lines, i);

            macros[line.label] = std::move(definition);
        }
        else if (macros.contains(line.mnem)) {
            std::vector<std::string> arguments;

            if (!line.operand.empty()) {
                arguments = split(line.operand, ',');
            }

            auto expanded = expandMacro(
                macros.at(line.mnem),
                arguments
            );

            // grug need stop removing labels
            // grug remember and put back
            size_t outputStart = output.size();

            processLines(
                expanded,
                macros,
                output,
                depth + 1
            );

            if (!line.label.empty()) {
                for (size_t j = outputStart; j < output.size(); j++) {
                    MacroLine emitted = parseMacroLine(output[j]);

                    // skip comments + blanks
                    if (emitted.mnem.empty()) continue;

                    if (!emitted.label.empty()) {
                        output.insert(output.begin()+j, line.label + "\tEQU\t*");
                    } else {
                        size_t start = output[j].find_first_not_of(" \t");
                        output[j] = line.label + "\t" + output[j].substr(start);
                    }

                    // grug need remember to stop
                    break;
                }
            }
        }
        else if (line.mnem == "MEND") {
            throw AssemblerException("Unexpected MEND");
        }
        else {
            output.push_back(lines[i]);
        }
    }
}

std::vector<std::string> preprocess(const std::vector<std::string> &source) {
    MacroTable macros;
    std::vector<std::string> output;

    processLines(source, macros, output);

    return output;
}