add_library(
    xcp
    src/xcp/XcpConfigCheck.cpp
    src/xcp/XcpMemoryMap.cpp
    src/xcp/XcpSlave.cpp
    src/xcp/XcpLogger.cpp
    src/xcp/can/XcpOnCanTransport.cpp
    src/xcp/udp/XcpOnUdpTransport.cpp)

target_include_directories(xcp PUBLIC include)

target_link_libraries(xcp PUBLIC cpp2can cpp2ethernet etl util)

if (BUILD_EXECUTABLE STREQUAL "unitTest")
    add_library(xcpMock INTERFACE)

    target_include_directories(xcpMock INTERFACE mock/gmock/include)

    target_link_libraries(xcpMock INTERFACE xcp gmock)
endif ()
