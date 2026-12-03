add_executable(socketCanTransceiverTest src/can/IncludeTest.cpp
                                        src/can/SocketCanTransceiverTest.cpp)

target_link_libraries(
    socketCanTransceiverTest
    PRIVATE
        asyncFreeRtos
        "-Wl,--whole-archive \"$<TARGET_FILE:bspMock>\" -Wl,--no-whole-archive"
        socketCanTransceiver
        bspMock
        utilMock
        gtest_main)

gtest_discover_tests(socketCanTransceiverTest
                     PROPERTIES LABELS "socketCanTransceiverTest")
