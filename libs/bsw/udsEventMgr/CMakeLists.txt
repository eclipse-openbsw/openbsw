add_library(
    udsEventMgr src/uds/DebounceCounter.cpp src/uds/DebounceImmediate.cpp
                src/uds/DebounceTimeBased.cpp src/uds/UdsEventManager.cpp)

target_include_directories(udsEventMgr PUBLIC include)

target_link_libraries(udsEventMgr PUBLIC etl udsFaultMgr)
