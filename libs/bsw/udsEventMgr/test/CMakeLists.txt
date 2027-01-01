add_executable(
    udsEventMgrTest
    src/uds/DebounceImmediateTest.cpp src/uds/DebounceCounterTest.cpp
    src/uds/DebounceTimeBasedTest.cpp src/uds/UdsEventManagerTest.cpp)

target_link_libraries(udsEventMgrTest PRIVATE udsEventMgr etl gtest_main)

gtest_discover_tests(udsEventMgrTest PROPERTIES LABELS "udsEventMgrTest")
