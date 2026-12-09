/* main.cpp
 * Cameron Peek
 * 9/12/26
 *
 **/

#include <ncurses.h>
#include <iostream>
#include "parser.hpp"

#include <format>
#include <fstream>
#include <ranges>

std::vector<std::string> sourceLines;
std::vector<std::string> listingLines;

size_t sourceOffset = 0;
size_t listingOffset = 0;

WINDOW * win;

WINDOW* headerWin;
WINDOW* sourceWin;
WINDOW* objectWin;
WINDOW* listingWin;
WINDOW* footerWin;

// get window sizes from term size
void createWindows() {
    int rows, cols;
    getmaxyx(stdscr, rows, cols);

    const int headerHeight = 3;
    const int footerHeight = 1;

    const int contentHeight = rows - headerHeight - footerHeight;

    // dividing the main section into two sections
    // upper and lower
    // upper is half the height, lower is what's left (wow it's the other half look at that)
    const int upperHeight = contentHeight/2;
    const int lowerHeight = contentHeight - upperHeight;

    // and we're gonna divide the upper section into two separate windows later
    // so same thing, just working with cols
    const int sourceWidth = cols / 2;
    const int objectWidth = cols - sourceWidth;

    // newwin (height, width, posY, posX)
    headerWin = newwin(headerHeight, cols, 0, 0);
    sourceWin = newwin(upperHeight, sourceWidth, headerHeight, 0);
    objectWin = newwin(upperHeight, objectWidth, headerHeight, sourceWidth);
    listingWin = newwin(lowerHeight, cols, headerHeight + upperHeight, 0);
    footerWin = newwin(footerHeight, cols, rows-footerHeight, 0);
}

void drawPane(WINDOW* win, const std::string& title) {
    werase(win);
    box(win, 0, 0);
    mvwprintw(win, 0, 2, " %s ", title.c_str());
}

void drawLines(WINDOW* win, const std::vector<std::string> lines, size_t offset) {
    int height, width;
    getmaxyx(win, height, width);

    for (int y=1; y<height-1; y++) {
        size_t index = offset + y - 1;

        if (index >= lines.size())
            break;

        mvwaddnstr(
            win,
            y, 2,
            lines[index].c_str(),
            width-3);
    }
}

void drawUI() {
    werase(headerWin);
    werase(footerWin);

    mvwprintw(headerWin, 0, 1, "SIC/XE Assembler");
    mvwprintw(headerWin, 2, 1, "[ Assembly ]   Symbols + Memory");

    drawPane(sourceWin, "Source");
    drawPane(objectWin,"Object Program");
    drawPane(listingWin, "Intermediate File");

    drawLines(sourceWin, sourceLines, sourceOffset);
    drawLines(listingWin, listingLines, listingOffset);

    mvwprintw(footerWin, 0, 1, "[A/D] Tabs  [O] Open  [R] Assemble  [Q] Quit");

    wnoutrefresh(headerWin);
    wnoutrefresh(sourceWin);
    wnoutrefresh(objectWin);
    wnoutrefresh(listingWin);
    wnoutrefresh(footerWin);

    doupdate();
}

void destroyWindows() {
    delwin(headerWin);
    delwin(sourceWin);
    delwin(objectWin);
    delwin(listingWin);
    delwin(footerWin);
}

// please hold while i invoke the ancient runes
void doCurses() {
    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);

    refresh();
    createWindows();

    bool running = true;

    while (running) {
        drawUI();

        int ch = getch();

        switch (ch) {
        case 'q':
        case 'Q':
            running = false;
            break;
        case KEY_RESIZE:
            destroyWindows();
            erase();
            refresh();
            createWindows();
            break;
        }
    }

    destroyWindows();
    endwin();

}

// some of the provided assembly files use \r line endings
// c++ getline() hates this because it wants \n
// so lets fix it

// this also normalizes windows CRLF line ends too
std::string fixLineEndings(const std::string& input) {
    std::string output;
    output.reserve(input.size());

    for (int i=0; i< input.size(); ++i) {
        // if we find a CR
        if (input[i] == '\r') {
            // replace it with LF
            output+='\n';

            // look ahead to see if the next char is LF
            if (i+1 < input.size() && input[i+1] == '\n') {
                // if it is, skip it. this handles CRLF
                // otherwise you end up with LFLF
                ++i;
            }
        } else {
            // everything else gets passed thru without modification
            output += input[i];
        }
    }

    return output;
}

void loadSource(const std::string& path) {
    std::ifstream file(path, std::ios::binary);

    if (!file.is_open()) {
        throw std::runtime_error("Couldn't open file " + path);
    }

    std::string contents((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

    std::istringstream source(fixLineEndings(contents));

    sourceLines.clear();
    sourceOffset = 0;

    std::string line;
    while (std::getline(source, line)) {
        sourceLines.push_back(line);
    }

}

int main(int argc, char* argv[]){
    //setupCurses();
    if(argc < 2){
        std::cerr << "no arguments :(((\n";
        return 1;
    }
    loadSource(argv[1]);
    Program prog = readAsm(sourceLines);

    //listingLines.clear();

    listingLines.push_back(std::format(
        "{:<8} {:<12} {:<10} {:<24}",
        "ADDR", "LABEL", "MNEMONIC", "OPERAND"
    ));
    for (const auto &section : prog.controlSections | std::views::values) {
        for (const auto &block : section.blocks | std::views::values) {
            for (const auto& line : block.lines) {
                listingLines.push_back(std::format(
                    "{:06X}  {:<12} {:<10} {}",
                    line.address,
                    line.label,
                    line.mnemonic,
                    line.operand
                ));
            }
        }
    }
    doCurses();
    return 0;
}


