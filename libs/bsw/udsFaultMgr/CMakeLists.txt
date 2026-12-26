add_library(udsFaultMgr src/uds/FaultManager.cpp src/uds/InhibitionTable.cpp)

target_include_directories(udsFaultMgr PUBLIC include)

target_link_libraries(udsFaultMgr PUBLIC etl)
