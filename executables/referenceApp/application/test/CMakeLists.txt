add_executable(
    xcpSystemTest
    src/systems/XcpSystemTest.cpp ../src/systems/XcpSharedMemory.cpp
    ../src/systems/XcpSystem.cpp ../src/systems/XcpUdpSystem.cpp)

target_include_directories(
    xcpSystemTest PRIVATE ../include ../../configuration/include
                          ${PROJECT_SOURCE_DIR}/libs/bsw/xcp/test/mock/include)

target_link_libraries(
    xcpSystemTest
    PRIVATE xcp
            lifecycleMock
            asyncMockImpl
            cpp2canMock
            cpp2ethernetMock
            lwipSocket
            utilMock
            gtest_main)

gtest_discover_tests(xcpSystemTest PROPERTIES LABELS "xcpSystemTest")
