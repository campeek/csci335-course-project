/* gui.hpp
 * Cameron Peek
 * 12/15/26
 *
 *
 */

#pragma once
#include <ncurses.h>
#include <string>
#include <vector>
#include <map>

enum class Tab {
    Assembly,
    SymbolsMem
};

enum class PaneId {
    Source,
    ObjectProgram,
    Intermediate,
    ControlSections,
    ProgramBlocks,
    Literals,
    SymbolTable
};

struct Pane {
    WINDOW* window = nullptr;

    std::string title;
    std::string header;
    std::vector<std::string> lines;
    int scrollOffset = 0;

    bool selectable = false;
    int selectedIndex = 0;
};

struct UIState {
    bool running = true;

    Tab activeTab = Tab::Assembly;

    PaneId assemblyFocus = PaneId::Source;
    PaneId symbolsFocus = PaneId::ControlSections;

    std::map<PaneId, Pane> panes;

    WINDOW* headerWin = nullptr;
    WINDOW* footerWin = nullptr;

    std::string selectedSection;

    std::vector<std::string> sectionNames;

    std::string errorMessage;

    const std::vector<PaneId> assemblyPanes {
        PaneId::Source,
        PaneId::ObjectProgram,
        PaneId::Intermediate
    };

    const std::vector<PaneId> memPanes {
        PaneId::ControlSections,
        PaneId::ProgramBlocks,
        PaneId::Literals,
        PaneId::SymbolTable
    };
};