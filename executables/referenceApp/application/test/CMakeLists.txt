add_executable(
    xcpSystemTest
    src/systems/XcpSystemTest.cpp
    src/systems/SystemTimeStub.cpp
    ../src/systems/XcpSharedMemory.cpp
    ../src/systems/XcpSystem.cpp
    ../src/systems/XcpUdpSystem.cpp)

target_include_directories(
    xcpSystemTest PRIVATE ../include ../../configuration/include
                          ${PROJECT_SOURCE_DIR}/libs/bsw/xcp/test/mock/include)

# XcpUdpSystem is behind PLATFORM_SUPPORT_ETHERNET. In the referenceApp build
# this is set globally via Options.cmake, but the test target needs it set
# explicitly.
target_compile_definitions(xcpSystemTest PRIVATE PLATFORM_SUPPORT_ETHERNET)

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
