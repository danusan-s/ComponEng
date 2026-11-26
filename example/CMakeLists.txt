file(GLOB BOUNCING_HELL_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
)
list(FILTER BOUNCING_HELL_SOURCES EXCLUDE REGEX ".*/editor_main\\.cpp$")

add_executable(Demo ${BOUNCING_HELL_SOURCES})

target_include_directories(Demo
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(Demo
  PRIVATE ComponEng
)

add_executable(Editor src/editor_main.cpp)
target_link_libraries(Editor PRIVATE ComponEd)
