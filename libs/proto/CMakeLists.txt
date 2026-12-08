add_library(est_proto
    src/crc32.cpp
    src/frame.cpp
    src/messages.cpp
    src/sequence.cpp)
add_library(est::proto ALIAS est_proto)
target_include_directories(est_proto PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(est_proto PUBLIC est::locate)
est_set_warnings(est_proto)
