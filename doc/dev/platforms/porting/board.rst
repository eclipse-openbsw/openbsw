..
   *******************************************************************************
   Copyright (c) 2026 Accenture

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

.. _porting_new_board:

Porting a New Board
===================

Overview
--------

A board port lives in ``executables/referenceApp/platforms/<board>``. It connects the generic
``referenceApp`` to the drivers of an existing MCU port (see :ref:`porting_new_mcu`). It holds
everything that differs between two boards with the same chip: pins, clocks, memory layout,
transceivers and the enabled features. Use ``nucleo_g474re`` as a minimal template and
``s32k148evb`` as the most complete one.

**Prerequisite:** the MCU port exists and its unit-test preset builds.

``<board>`` is the board folder name (``nucleo_g474re``). ``<soc>`` is the Bazel SoC
constraint of the MCU port (``stm32g4``). ``<platform>`` is the name of the Bazel firmware
platform of the board (``stm32g4``).

File Tree
---------

``+`` marks a new file or folder, ``~`` an existing file to change.

.. code-block:: text

    openbsw/
    ├── executables/referenceApp/platforms/
    │   └── + <board>/
    │       ├── + Options.cmake                   OPENBSW_PLATFORM, chip, PLATFORM_SUPPORT_*
    │       ├── + CMakeLists.txt                  subdirectories, RTOS port aliases
    │       ├── + main/
    │       │   ├── + CMakeLists.txt, BUILD.bazel
    │       │   ├── + include/lifecycle/StaticBsp.h
    │       │   ├── + include/systems/*System.h
    │       │   ├── + src/main.cpp                platform callouts, early init hook
    │       │   ├── + src/lifecycle/StaticBsp.cpp
    │       │   ├── + src/systems/*System.cpp     BspSystem, CanSystem, ...
    │       │   ├── + src/os/isr/isr_*.cpp        interrupt handlers
    │       │   ├── + src/osHooks/freertos/osHooks.cpp
    │       │   ├── + src/osHooks/threadx/osHooks.cpp
    │       │   ├── + src/bsp/threadx/tx_*.c/.S   ThreadX low level init
    │       │   ├── + src/bsp/startUp.S           only if not part of the MCU port
    │       │   └── + linkerscript/application.ld
    │       ├── + bspConfiguration/
    │       │   ├── + CMakeLists.txt, BUILD.bazel
    │       │   ├── + include/bsp/uart/UartConfig.h
    │       │   ├── + src/bsp/uart/UartConfig.cpp
    │       │   ├── + src/bsp/stdIo/stdIo.cpp
    │       │   ├── + include/bsp/can/canConfiguration.h       (optional)
    │       │   ├── + include/bsp/io/..., bsp/adc/...          (optional)
    │       │   └── + include/bsp/eeprom/EepromConfiguration.h (optional)
    │       ├── + freeRtosCoreConfiguration/
    │       │   └── + include/os/FreeRtosPlatformConfig.h
    │       ├── + threadXCoreConfiguration/
    │       │   └── + include/tx_user.h
    │       ├── + ethConfiguration/include/ethConfig.h          (optional)
    │       └── + safety/
    │           ├── + safeLifecycle/              SafetyManager
    │           ├── + safeIo/                                  (optional)
    │           └── + safeMemory/                 MPU, ROM check (optional)
    ├── ~ CMakeLists.txt                          only for Ethernet: OPENBSW_PLATFORM_DIR
    ├── ~ CMakePresets.json                       <board>-freertos / -threadx
    ├── bazel/platform/
    │   └── ~ BUILD.bazel                         firmware platform
    ├── ~ .bazelrc                                build:<platform>, build:<platform>_threadx
    └── doc/dev/
        ├── + platforms/<board>/index.rst         board documentation page, or a section in
        │                                         the page of the MCU family
        └── ~ index.rst                           add a new page to "Platforms"

Every module folder also has ``module.spec`` and, if documented, ``doc/index.rst``.

Files and Interfaces
--------------------

.. list-table::
    :header-rows: 1
    :widths: 30 45 25

    * - File
      - Implements
      - Required
    * - ``main/src/main.cpp``
      - ``main()``, ``platform::platformLifecycleAdd()``, ``platform::getStaticBsp()``,
        early init hook called by the startup code (``SystemInit()`` on ``stm32``,
        ``boardInit()`` on ``s32k1xx``)
      - always
    * - ``main/.../StaticBsp.h/.cpp``
      - Owns and initializes the MCU drivers. ``getEepromDriver()`` only for
        ``PLATFORM_SUPPORT_STORAGE``
      - always
    * - ``main/.../BspSystem.h/.cpp``
      - ``lifecycle::ILifecycleComponent`` running the cyclic driver tasks
      - only if a driver needs a cyclic task
    * - ``setupApplicationsIsr()`` in ``main.cpp`` or the ThreadX ``osHooks.cpp``
      - Enables the peripheral interrupts. Called by ``tx_initialize_low_level.S`` and by
        the ``s32k1xx`` FreeRTOS port. Empty on ``stm32``
      - ThreadX, or if the FreeRTOS port calls it
    * - ``main/src/os/isr/isr_*.cpp``
      - Interrupt handlers that forward to the drivers
      - always
    * - ``main/src/osHooks/...``
      - RTOS hooks (idle, tick, stack overflow)
      - always
    * - ``main/linkerscript``
      - Memory layout of the board's chip variant
      - always
    * - ``bspConfiguration/.../UartConfig``
      - Terminal UART instance and pins for ``bsp::Uart``
      - always
    * - ``bspConfiguration/.../stdIo.cpp``
      - ``putByteToStdout()``, ``getByteFromStdin()`` from ``util/stream/BspStubs.h``
      - always
    * - ``freeRtosCoreConfiguration``, ``threadXCoreConfiguration``
      - ``FreeRtosPlatformConfig.h`` (CPU clock, stack sizes), ``tx_user.h``
      - always
    * - ``safety/safeLifecycle``
      - ``SafetyManager`` used by the safety supervisor
      - always
    * - ``main/.../CanSystem.h/.cpp``, ``bspConfiguration/.../canConfiguration.h`` (if the
        CAN driver needs one)
      - ``can::ICanSystem``, ``lifecycle::ILifecycleComponent``, ``systems::getCanSystem()``
        in ``main.cpp``
      - ``PLATFORM_SUPPORT_CAN``
    * - ``main/.../<Board>EthernetSystem``, ``ethConfiguration``
      - ``ethernet::IEthernetDriverSystem``, ``ethConfig.h``
      - ``PLATFORM_SUPPORT_ETHERNET``
    * - ``bspConfiguration/.../eeprom``
      - ``eeprom::IEepromDriver`` instance in ``StaticBsp``
      - ``PLATFORM_SUPPORT_STORAGE``
    * - ``bspConfiguration/.../io``, ``adc``
      - Pin tables for ``Output``, ``DigitalInput``, ``AnalogInput``, ``OutputPwm``
      - ``PLATFORM_SUPPORT_IO``
    * - ``safety/safeIo``
      - Safe state of the outputs
      - ``PLATFORM_SUPPORT_IO``
    * - ``main/src/os/isr/isr_wdg.cpp``
      - Watchdog interrupt handler, forwards to the fault handler
      - ``PLATFORM_SUPPORT_WATCHDOG``
    * - ``safety/safeMemory``
      - MPU setup, protected regions, ROM check
      - ``PLATFORM_SUPPORT_MPU``, ``PLATFORM_SUPPORT_ROM_CHECK``

Optional files are only required if the matching ``PLATFORM_SUPPORT_*`` option is ``ON`` in
``Options.cmake``.

Startup Sequence
----------------

.. uml::
    :scale: 100%

    skinparam shadowing false
    participant "startup code\n(MCU)" as SU
    participant "main.cpp\n(board)" as M
    participant "StaticBsp\n(board)" as SB
    participant "app_main\n(generic)" as APP
    participant "LifecycleManager" as LM
    participant "RTOS" as OS

    SU -> M : SystemInit() / boardInit()
    note right: clocks, watchdog off,\nno C++ constructors yet
    SU -> SU : constructors
    SU -> M : main()
    M -> SB : init()
    M -> APP : app_main()
    APP -> M : platformLifecycleAdd(level 1..9)
    M -> LM : addComponent(BspSystem, CanSystem, ...)
    APP -> OS : start scheduler
    OS -> M : setupApplicationsIsr()
    note right: enable CAN, UART ... IRQs\n(ThreadX and s32k1xx FreeRTOS port,\nempty on stm32)
    LM -> LM : init / run components

Build System Changes
--------------------

CMake
+++++

.. list-table::
    :header-rows: 1
    :widths: 32 68

    * - File
      - Change
    * - ``<board>/Options.cmake``
      - Set ``OPENBSW_PLATFORM`` to the MCU folder name, the chip variable (for example
        ``STM32_CHIP``) and every ``PLATFORM_SUPPORT_*`` option. Included by the root
        ``CMakeLists.txt`` for ``BUILD_EXECUTABLE=referenceApp``.
    * - ``<board>/CMakeLists.txt``
      - Add ``bspConfiguration``, ``safety``, ``main`` and, depending on ``BUILD_TARGET_RTOS``,
        ``freeRtosCoreConfiguration`` or ``threadXCoreConfiguration``. Create the aliases
        ``freeRtosPort`` and ``freeRtosPortImpl``, or ``threadXPort`` and ``threadXPortImpl``,
        to the RTOS port of the MCU.
    * - ``<board>/main/CMakeLists.txt``
      - Library ``main`` linked with the MCU drivers, ``bspConfiguration``, ``lifecycle`` and
        ``safeSupervisor``. Library ``startUp`` with the linker script in
        ``PROP_LINKER_SCRIPT``. Link ``main`` as whole archive.
    * - ``<board>/bspConfiguration/CMakeLists.txt``
      - Library ``bspConfiguration`` with the configuration headers and ``stdIo.cpp``.
    * - ``CMakePresets.json``
      - Add ``<board>-freertos`` and ``<board>-threadx``: ``BUILD_EXECUTABLE=referenceApp``,
        ``BUILD_TARGET_PLATFORM=<BOARD>``, ``BUILD_TARGET_RTOS``, the chip variable,
        ``toolchainFile`` and ``binaryDir=build/<preset>``. Add matching ``buildPresets``.
        ``BUILD_TARGET_PLATFORM`` in lower case must match the board folder name. The preset
        name is free (``nucleo-g474re-freertos``, ``s32k148-freertos``).
    * - ``CMakeLists.txt`` (root)
      - Only for ``PLATFORM_SUPPORT_ETHERNET``. Map ``BUILD_TARGET_PLATFORM`` to
        ``OPENBSW_PLATFORM_DIR=platforms/<mcu>``, which provides ``lwipSysArch``.

Bazel
+++++

.. list-table::
    :header-rows: 1
    :widths: 32 68

    * - File
      - Change
    * - ``<board>/**/BUILD.bazel``
      - One target per board module, for example ``freertos_os_hooks`` in ``main`` and
        ``freertos_core_configuration``.
    * - ``bazel/platform/BUILD.bazel``
      - Add the firmware ``platform``. Its name ``<platform>`` is free. Existing ones are
        named after the SoC (``stm32g4``, ``s32k148``). A second board with the same SoC
        needs its own name, for example the board name. Set the ``<soc>`` constraint of the
        MCU and the ``flags``: the ``//bazel/config/features`` values matching
        ``Options.cmake``, the RTOS, and the label flags pointing to the MCU drivers, the
        RTOS port and the board modules. Copy the platform of a board with the same MCU. For
        ThreadX add a ``<platform>_threadx`` variant with ``parents = [":<platform>"]`` that
        only overrides the RTOS flags.
    * - ``.bazelrc``
      - Add ``build:<platform> --platforms=//bazel/platform:<platform>`` and the same for
        ``<platform>_threadx``.

CI Changes
----------

.. code-block:: text

    openbsw/
    ├── .ci/
    │   ├── ~ build.py                     BuildOpTpl for <board>-freertos / -threadx
    │   └── + <board>_pytest.py            (optional) hardware-in-the-loop tests
    └── .github/workflows/
        ├── ~ build.yml                    preset matrix
        └── ~ bazel.yml                    firmware build steps

.. list-table::
    :header-rows: 1
    :widths: 32 68

    * - File
      - Change
    * - ``.ci/build.py``
      - Add a ``BuildOpTpl`` per board preset with ``config_cmd``, ``build_cmd``,
        ``platforms=["arm"]`` and ``build_dir="build/<preset>"``.
    * - ``.github/workflows/build.yml``
      - Add both presets to ``matrix.preset`` and an ``include`` entry per preset with
        ``platform: arm`` and ``config: RelWithDebInfo``. The ELF artifact upload runs
        automatically for ``arm`` presets.
    * - ``.github/workflows/bazel.yml``
      - Add a step running ``bazel build --config=<platform> //...`` and one for
        ``--config=<platform>_threadx``.
    * - ``.ci/<board>_pytest.py``
      - Optional. Hardware-in-the-loop tests like ``s32k148_pytest.py``. Needs a self-hosted
        runner with the board attached.

Steps
-----

Always set up the build system first, then adapt the files one at a time.

#. **Skeleton.** Copy the board folder of the closest board with the same MCU and rename it.
   Set all optional ``PLATFORM_SUPPORT_*`` options to ``OFF`` in ``Options.cmake``.
#. **Presets.** Add ``<board>-freertos`` and ``<board>-threadx`` to ``CMakePresets.json``,
   including ``buildPresets``. Build until it links.

   .. code-block:: bash

       cmake --preset <board>-freertos
       cmake --build --preset <board>-freertos

#. **CI.** Add the presets to ``.ci/build.py`` and ``build.yml``. Add the Bazel platforms,
   the ``.bazelrc`` configs and the ``bazel.yml`` steps.
#. **Bring-up.** Adapt the clock values, linker script, ``UartConfig`` and ``main.cpp`` until
   the console prints on the terminal UART.
#. **Features.** Enable one ``PLATFORM_SUPPORT_*`` option at a time. Add the matching system
   (for example ``CanSystem``) and configuration, and update the Bazel platform flags.
#. **Documentation.** Add ``doc/dev/platforms/<board>/index.rst``. If the boards of the MCU
   family share one page (``doc/dev/platforms/stm32``), add the board to that page instead.
