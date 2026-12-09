cmake_minimum_required(VERSION 3.16)

project(sicxe)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)

find_package(Curses REQUIRED)

add_executable(sicxe
	src/main.cpp
    src/parser.cpp
	src/literal.cpp
	src/macro_processor.cpp
	src/expression.cpp
)

target_include_directories(sicxe PRIVATE
	include
	${CURSES_INCLUDE_DIR}
)

target_link_libraries(sicxe PRIVATE
	${CURSES_LIBRARIES}
)
