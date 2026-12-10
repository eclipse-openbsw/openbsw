add_executable(
    xcpTest
    src/xcp/XcpConfigCheckTest.cpp
    src/xcp/XcpMemoryMapTest.cpp
    src/xcp/XcpSlaveTest.cpp
    src/xcp/can/XcpOnCanTransportTest.cpp
    src/xcp/udp/XcpOnUdpTransportTest.cpp)

target_include_directories(xcpTest PRIVATE mock/include)

target_link_libraries(
    xcpTest
    PRIVATE xcp
            utilMock
            xcpMock
            cpp2canMock
            cpp2ethernetMock
            bspMock
            etl
            gmock
            gtest_main)

gtest_discover_tests(xcpTest PROPERTIES LABELS "xcpTest")
