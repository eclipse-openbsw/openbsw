add_executable(
    udsFaultMgrTest
    src/uds/FaultManagerTest.cpp src/uds/InhibitionTableTest.cpp
    src/uds/MockCompatibilityTest.cpp)

target_include_directories(udsFaultMgrTest PRIVATE mock/include)

target_link_libraries(udsFaultMgrTest PRIVATE udsFaultMgr etl gmock_main)

gtest_discover_tests(udsFaultMgrTest PROPERTIES LABELS "udsFaultMgrTest")
