/* main.cpp
 * Cameron Peek
 * 9/12/26
 *
 **/

#include "AssemblerException.hpp"
#include "gui.hpp"
#include "parser.hpp"
#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <list>
#include <ncurses.h>
#include <ranges>

std::vector<std::string> sourceLines;
std::vector<std::string> listingLines;

std::string sourcePath;

size_t sourceOffset = 0;
size_t listingOffset = 0;

WINDOW * win;

WINDOW* headerWin;
WINDOW* sourceWin;
WINDOW* objectWin;
WINDOW* listingWin;
WINDOW* footerWin;

Program prog;

void initPanes(UIState& ui) {
    ui.panes[PaneId::Source].title = "Source";
    ui.panes[PaneId::ObjectProgram].title = "Object Program";
    ui.panes[PaneId::Intermediate].title = "Intermediate File";

    ui.panes[PaneId::ControlSections].title = "Control Sections";
    ui.panes[PaneId::ProgramBlocks].title = "Program Blocks";
    ui.panes[PaneId::Literals].title = "Literal Table";
    ui.panes[PaneId::SymbolTable].title = "Symbol Table";

    ui.panes.at(PaneId::Intermediate).header = std::format(
        "{:>4} {:>6} {:<10} {:<8} {:<20} {:<8}",
        "LINE", "ADDR", "LABEL", "MNEM", "OPERAND", "OBJCODE"
    );

    ui.panes.at(PaneId::ControlSections).header = std::format(
    "{:<12} {:>6}",
    "SECTION", "LENGTH");

    ui.panes.at(PaneId::ProgramBlocks).header = std::format(
        "{:<12} {:>5} {:>6} {:>6}",
        "BLOCK", "INDEX", "START", "LENGTH"
    );

    ui.panes.at(PaneId::Literals).header = std::format(
        "{:<12} {:>6} {:>6} {:>3}",
        "LITERAL", "OFFSET", "ADDR", "LEN"
    );

    ui.panes.at(PaneId::SymbolTable).header = std::format(
        "{:<10} {:<10} {:>6} {:>6} {:>4}",
        "SYMBOL", "BLOCK", "OFFSET", "ADDR", "TYPE"
    );

    ui.panes.at(PaneId::ControlSections).selectable = true;
}


void switchTab(UIState& ui) {
    ui.activeTab = ui.activeTab == Tab::Assembly ? Tab::SymbolsMem : Tab::Assembly;

    const auto& activePanes = ui.activeTab == Tab::Assembly? ui.assemblyPanes : ui.memPanes;

    for (PaneId id : activePanes) {
        WINDOW* win = ui.panes.at(id).window;

        if (win) touchwin(win);
    }
}

PaneId& focusedPane(UIState& ui) {
    return ui.activeTab == Tab::Assembly? ui.assemblyFocus : ui.symbolsFocus;
}
// get window sizes from term size
void createWindows(UIState& ui) {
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

    const int leftWidth = cols / 2;
    const int rightWidth = cols - leftWidth;

    // and we're gonna divide the upper section into two separate windows later
    // so same thing, just working with cols
    const int sourceWidth = cols / 2;
    const int objectWidth = cols - sourceWidth;

    ui.headerWin = newwin(headerHeight, cols, 0, 0);
    ui.footerWin = newwin(footerHeight, cols, rows-footerHeight, 0);

    // setup asm tab
    // newwin (height, width, posY, posX)
    ui.panes.at(PaneId::Source).window = newwin(upperHeight, sourceWidth, headerHeight, 0);
    ui.panes.at(PaneId::ObjectProgram).window = newwin(upperHeight, objectWidth, headerHeight, sourceWidth);
    ui.panes.at(PaneId::Intermediate).window = newwin(lowerHeight, cols, headerHeight + upperHeight, 0);

    // setup mem tab
    const int sectionHeight = contentHeight / 3;
    const int blockHeight = contentHeight / 3;
    const int literalHeight = contentHeight - sectionHeight - blockHeight;

    ui.panes.at(PaneId::ControlSections).window = newwin(sectionHeight, leftWidth, headerHeight, 0);
    ui.panes.at(PaneId::ProgramBlocks).window = newwin(blockHeight, leftWidth, headerHeight + sectionHeight, 0);
    ui.panes.at(PaneId::Literals).window = newwin(literalHeight, leftWidth, headerHeight + sectionHeight + blockHeight, 0);
    ui.panes.at(PaneId::SymbolTable).window = newwin(contentHeight, rightWidth, headerHeight, leftWidth);
}

void drawPane(const Pane& pane, bool focused) {
    WINDOW* win = pane.window;

    if (!win) return;

    werase(win);

    if (focused) wattron(win, A_BOLD|A_REVERSE);

    box(win, 0, 0);
    mvwprintw(win, 0, 2, " %s ", pane.title.c_str());

    if (focused) wattroff(win, A_BOLD|A_REVERSE);

    int height, width;
    getmaxyx(win, height, width);

    int startY = 1;

    if (!pane.header.empty()) {
        wattron(win, A_BOLD);
        mvwaddnstr(win, startY, 2, pane.header.c_str(), width-3);
        wattroff(win, A_BOLD);
        ++startY;
    }

    for (int y=startY; y<height - 1; y++) {
        int index = pane.scrollOffset + y - startY;

        if (index >= pane.lines.size()) break;

        bool selected = pane.selectable && index == pane.selectedIndex;

        if (selected) wattron(win, A_REVERSE);

        mvwaddnstr(win, y, 2, pane.lines[index].c_str(), width - 3);

        if (selected) wattroff(win, A_REVERSE);
    }

    wnoutrefresh(win);
}

void drawHeader(const UIState& ui) {
    werase(ui.headerWin);

    mvwprintw(ui.headerWin, 0, 1, "SIC/XE Assembler :)");

    const char* tabs = ui.activeTab == Tab::Assembly ?
    "[ ASSEMBLY ]    SYMBOLS+MEMORY" :
    "  ASSEMBLY    [ SYMBOLS+MEMORY ]";

    mvwprintw(ui.headerWin, 2, 1, "%s", tabs);

    wnoutrefresh(ui.headerWin);
}

void drawFooter(const UIState& ui) {
    werase(ui.footerWin);


    if (!ui.errorMessage.empty()) {
        wattron(ui.footerWin, COLOR_PAIR(1) | A_BOLD);

        mvwaddnstr(ui.footerWin, 0, 1, ui.errorMessage.c_str(), getmaxx(ui.footerWin) - 2);

        wattroff(ui.footerWin, COLOR_PAIR(1) | A_BOLD);
    }
    else {
        mvwprintw(ui.footerWin, 0, 1,
            "[TAB] Tabs  [AS] Focus  [Arrows | WS] Scroll  "
            "[O] Open  [R] Assemble  [Q] Quit");
    }

    wnoutrefresh(ui.footerWin);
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

void drawUI(UIState& ui) {
    drawHeader(ui);

    const auto& activePanes = ui.activeTab == Tab::Assembly ? ui.assemblyPanes : ui.memPanes;

    for (auto id : activePanes) {
        drawPane(ui.panes.at(id), id == focusedPane(ui));
    }

    drawFooter(ui);
    doupdate();
}

void destroyWindows(UIState& ui) {
    for (auto& pane : ui.panes | std::views::values) {
        if (pane.window) {
            delwin(pane.window);
            pane.window = nullptr;
        }
    }

    if (ui.headerWin) {
        delwin(ui.headerWin);
        ui.headerWin = nullptr;
    }
    if (ui.footerWin) {
        delwin(ui.footerWin);
        ui.footerWin = nullptr;
    }
}

void moveFocus(UIState& ui, int delta) {
    const auto& panes = ui.activeTab == Tab::Assembly ? ui.assemblyPanes : ui.memPanes;

    PaneId& focus = focusedPane(ui);

    int index = std::ranges::find(panes, focus) - panes.begin();
    int count = panes.size();

    index = (index+delta+count) % count;

    focus = panes[index];
}

void scrollPane(UIState& ui, int delta) {
    auto& pane = ui.panes.at(focusedPane(ui));

    if (!pane.window || pane.lines.empty())
        return;

    int visibleLines =
        getmaxy(pane.window) - 2 - !pane.header.empty();

    if (visibleLines <= 0)
        return;

    int count = static_cast<int>(pane.lines.size());
    int maxOffset = std::max(0, count - visibleLines);

    if (pane.selectable) {
        pane.selectedIndex = std::clamp(
            pane.selectedIndex + delta,
            0,
            count - 1
        );

        // Selection moved above visible area
        if (pane.selectedIndex < pane.scrollOffset)
            pane.scrollOffset = pane.selectedIndex;

        // Selection moved below visible area
        if (pane.selectedIndex >= pane.scrollOffset + visibleLines)
            pane.scrollOffset =
                pane.selectedIndex - visibleLines + 1;
    } else {
        pane.scrollOffset += delta;
    }

    pane.scrollOffset = std::clamp(
        pane.scrollOffset, 0, maxOffset
    );
}


void populateBlocks(UIState& ui, const ControlSection& section) {
    auto& lines = ui.panes.at(PaneId::ProgramBlocks).lines;

    lines.clear();

    for (const auto& [name, block] : section.blocks) {
        lines.push_back(std::format(
            "{:<12} {:>5} {:06X} {:06X}",
            name,
            block.index,
            block.startAddr,
            block.length
        ));
    }
}

void populateSymbols(UIState& ui, const ControlSection& section) {
    auto& lines = ui.panes.at(PaneId::SymbolTable).lines;
    lines.clear();

    for (const auto& [name, symbol] : section.symtab) {
        lines.push_back(std::format(
            "{:<10} {:<10} {:06X} {:06X} {:>4}",
            name,
            symbol.relative ? symbol.blockName : "-",
            symbol.value,
            symbol.value,
            symbol.relative ? "REL" : "ABS"
        ));
    }
}

void populateLiterals(UIState& ui, const ControlSection& section) {
    auto& lines = ui.panes.at(PaneId::Literals).lines;
    lines.clear();

    for (const auto& [name, literal] : section.littab) {
        lines.push_back(std::format(
            "{:<12} {:06X} {:>6} {:>3}",
            name,
            literal.address,
            literal.dumped
                ? std::format("{:06X}", literal.address)
                : "------",
            literal.length
        ));
    }
}
void selectPaneItem(UIState& ui, const Program& program) {
    PaneId id = focusedPane(ui);

    const Pane& pane = ui.panes.at(id);

    if (!pane.selectable || pane.lines.empty()) return;

    if (id == PaneId::ControlSections) {
        ui.selectedSection = ui.sectionNames.at(pane.selectedIndex);

        const ControlSection section = program.controlSections.at(ui.selectedSection);

        populateBlocks(ui, section);
        populateSymbols(ui, section);
        populateLiterals(ui, section);

        ui.panes.at(PaneId::ProgramBlocks).scrollOffset = 0;
        ui.panes.at(PaneId::SymbolTable).scrollOffset = 0;
        ui.panes.at(PaneId::Literals).scrollOffset = 0;
    }
}

void handleInput(UIState& ui, int ch) {
    switch (ch) {
    case 'q':
    case 'Q':
        ui.running = false;
        break;

    case '\t':
        switchTab(ui);
        break;
    case 'a':
    case KEY_LEFT:
        moveFocus(ui, -1);
        break;
    case 'd':
    case KEY_RIGHT:
        moveFocus(ui, 1);
        break;
    case KEY_UP:
    case 'w':
        scrollPane(ui, -1);
        break;
    case KEY_DOWN:
    case 's':
        scrollPane(ui, 1);
        break;

    case '\n':
    case KEY_ENTER:
        selectPaneItem(ui, prog);
        break;

    case KEY_RESIZE:
        destroyWindows(ui);
        erase();
        refresh();
        createWindows(ui);
        break;
    }
}

void populateSections(UIState& ui, const Program& program) {

    Pane& pane = ui.panes.at(PaneId::ControlSections);
    auto& lines = pane.lines;

    lines.clear();
    ui.sectionNames.clear();

    for (const auto& [name, section] : program.controlSections) {
        ui.sectionNames.push_back(name);

        lines.push_back(std::format(
            "{:<12} {:06X}",
            name,
            section.length));
    }

    auto itr = std::ranges::find(ui.sectionNames, ui.selectedSection);

    pane.selectedIndex = itr != ui.sectionNames.end() ? static_cast<int>(itr - ui.sectionNames.begin()) : 0;

    pane.scrollOffset = 0;
}



void populateMemoryTab(UIState& ui, const Program& program) {
    populateSections(ui, program);

    if (program.controlSections.empty()) {
        ui.selectedSection.clear();
        ui.panes.at(PaneId::ProgramBlocks).lines.clear();
        ui.panes.at(PaneId::SymbolTable).lines.clear();
        ui.panes.at(PaneId::Literals).lines.clear();
        return;
    }

    if (!program.controlSections.contains(ui.selectedSection))
        ui.selectedSection = program.controlSections.begin()->first;

    const auto& section =
        program.controlSections.at(ui.selectedSection);

    populateBlocks(ui, section);
    populateSymbols(ui, section);
    populateLiterals(ui, section);
}

void writeFiles(const Program& program, const std::filesystem::path& sourcePath) {
    auto outputPath = sourcePath;

    outputPath.replace_extension(".obj");

    std::ofstream objOut(outputPath);

    if (!objOut)
        throw AssemblerException("Unable to open object output file");

    for (const auto& record: generateObjectProgram(program)) {
        objOut<<record<<'\n';
    }
    objOut.close();

    if (!objOut)
        throw AssemblerException("Unable to write object output file");

    outputPath.replace_extension(".lst");

    std::ofstream intOut(outputPath);

    if (!intOut)
        throw AssemblerException("Unable to open listing output file");

    for (const auto& line : listingLines) {
        intOut << line << '\n';
    }

    intOut.close();

    if (!intOut)
        throw AssemblerException("Unable to write listing output file");

}

void assemble() {

    prog = readAsm(sourceLines);

    generateObjCode(prog);
    for (const auto &section : prog.controlSections | std::views::values) {
        for (const auto &block : section.blocks | std::views::values) {
            for (const auto& line : block.lines) {
                listingLines.push_back(std::format(
                    "{:>4} {:06X} {:<10} {:<8} {:<20} {:<8}",
                    line.lineNumber,
                    line.address,
                    line.label,
                    line.mnemonic,
                    line.operand,
                    formatObjectCode(line.objectCode)
                ));
            }
        }
    }

    writeFiles(prog, sourcePath);


    //generateObjCode(prog);
}

// please hold while i invoke the ancient runes
void doCurses() {
    initscr();

    if (has_colors()) {
        start_color();
        use_default_colors();
        init_pair(1, COLOR_RED, -1);
    }

    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);

    UIState ui;

    initPanes(ui);

    try {
        ui.errorMessage.clear();
        assemble();
        populateMemoryTab(ui, prog);
        ui.panes.at(PaneId::Source).lines = sourceLines;
        ui.panes.at(PaneId::Intermediate).lines = listingLines;

        ui.panes.at(PaneId::ObjectProgram).lines = generateObjectProgram(prog);
        ui.panes.at(PaneId::ObjectProgram).scrollOffset = 0;
    } catch (const AssemblerException& e) {
        ui.errorMessage = std::format("LINE {}: {}", e.lineNumber, e.what());
    } catch (const std::exception& e) {
        ui.errorMessage = e.what();
    }
    refresh();
    createWindows(ui);

    while (ui.running) {
        drawUI(ui);
        int ch = getch();
        handleInput(ui, ch);
    }

    destroyWindows(ui);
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

    sourcePath = argv[1];
    loadSource(sourcePath);
    sourceLines = preprocess(sourceLines);
    doCurses();

    /*std::vector<std::string> preprocessed = preprocess(sourceLines);

    for (std::string line : preprocessed) {
        std::cout << line << "\n";
    }*/
    //assemble();
    //generateObjCode(prog);
    return 0;
}


