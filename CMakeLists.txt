cmake_minimum_required(VERSION 3.20)
project(MojProjekt VERSION 1.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Podłączenie lokalnego FTXUI (w 100% offline)
add_subdirectory(thirdparty/FTXUI-7.0.3)

add_executable(app src/main.cpp)
target_link_libraries(app PRIVATE ftxui::screen ftxui::dom ftxui::component)

# Automatyczne kopiowanie folderu doc obok pliku wykonywalnego przy każdym budowaniu
add_custom_command(TARGET app POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${CMAKE_CURRENT_SOURCE_DIR}/src/doc
    $<TARGET_FILE_DIR:app>/doc
)
