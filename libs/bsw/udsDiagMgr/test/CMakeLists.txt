add_executable(udsDiagMgrTest src/uds/DiagManagerTest.cpp)

target_link_libraries(udsDiagMgrTest PRIVATE udsDiagMgr etl gtest_main)

gtest_discover_tests(udsDiagMgrTest PROPERTIES LABELS "udsDiagMgrTest")
