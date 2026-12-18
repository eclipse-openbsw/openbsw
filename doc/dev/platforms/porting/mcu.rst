..
   *******************************************************************************
   Copyright (c) 2026 Accenture

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

.. _porting_new_mcu:

Porting a New MCU
=================

Overview
--------

An MCU port lives in ``platforms/<mcu>`` and implements the BSW layer interfaces for one chip
family (see :ref:`porting_new_platform`). It contains no board specific values. Pins, clock
frequencies, memory layout and enabled features belong to the board
(see :ref:`porting_new_board`). ``platforms/stm32`` is a compact template.

Placeholders used on this page:

- ``<mcu>``: folder name of the MCU port and value of ``OPENBSW_PLATFORM`` (``stm32``).
- ``<chip>``: one chip of the family (``stm32g474re``).
- ``<soc>``: Bazel SoC constraint, one per chip family (``stm32g4``, ``stm32f4``).

File Tree
---------

``+`` marks a new file or folder, ``~`` an existing file to change.

.. code-block:: text

    openbsw/
    ├── platforms/
    │   └── + <mcu>/
    │       ├── + CMakeLists.txt                  CMake entry of the MCU port
    │       ├── + cmake/
    │       │   └── + <chip>.cmake                for several chips: defines, startup file
    │       ├── + bsp/
    │       │   ├── + CMakeLists.txt              driver list, unit-test subset
    │       │   ├── + bspMcu/                     registers, startup, reset
    │       │   ├── + bspClock/
    │       │   ├── + bspTimer/
    │       │   ├── + bspInterruptsImpl/
    │       │   ├── + bspUart/
    │       │   ├── + bspCan/, + <x>CanTransceiver/        (optional)
    │       │   ├── + bspIo/, + bspAdc/, + <pwm driver>/    (optional)
    │       │   ├── + bspEepromDriver/                      (optional)
    │       │   └── + bspEthernet/                          (optional)
    │       ├── + 3rdparty/
    │       │   ├── + freertos_<core>/            FreeRTOS port, if not available yet
    │       │   └── + threadx/                    ThreadX port, if not available yet
    │       ├── + etlImpl/
    │       ├── + lwipSysArch/                    (optional)
    │       ├── + hardFaultHandler/               (optional)
    │       ├── + safety/safeBspMcuWatchdog/      (optional)
    │       └── + unitTest/
    │           └── + CMakeLists.txt              config for the host unit-test build
    ├── ~ CMakeLists.txt                          unit-test branch for <mcu>
    ├── ~ CMakePresets.json                       tests-<mcu>-debug / -release
    ├── cmake/toolchains/
    │   └── ~ ArmNoneEabi-common.cmake            only for a new CPU core
    ├── bazel/
    │   ├── platform/
    │   │   ├── constraints/soc/
    │   │   │   └── ~ BUILD.bazel                 <soc> constraint
    │   │   └── ~ BUILD.bazel                     <soc>_unit_test platform
    │   └── toolchain/arm_none_eabi/gcc/
    │       └── ~ arm_none_eabi_gcc_cc_toolchain_config.bzl   only for a new CPU core
    ├── ~ .bazelrc                                build:<soc>_unit_test
    └── doc/dev/
        ├── + modules/<mcu>.rst                   module documentation page
        └── ~ index.rst                           add the page to "Software Modules"

Every driver module has the same layout:

.. code-block:: text

    bsp<Driver>/
    ├── CMakeLists.txt
    ├── BUILD.bazel
    ├── module.spec
    ├── doc/index.rst
    ├── include/...
    ├── src/...
    └── test/          (optional, host unit tests with mocks)

Files and Interfaces
--------------------

.. list-table::
    :header-rows: 1
    :widths: 25 50 25

    * - Module
      - Implements
      - Required
    * - ``bspMcu``
      - ``reset/softwareSystemReset.h``, ``mcu/mcu.h``, vendor register headers, startup
        code (vector table, call of the board's early init hook, ``main()``)
      - always
    * - ``bspClock``
      - PLL and clock tree setup, called by the board
      - always
    * - ``bspTimer``
      - ``bsp/timer/SystemTimer.h``: ``initSystemTimer()``, ``getSystemTicks*()``,
        ``getSystemTime*()``, ``sysDelayUs()``, ``getFastTicks*()``. May be implemented by
        the board instead (``s32k148evb``: ``bspConfiguration/.../SystemTimer.cpp``)
      - always
    * - ``bspInterruptsImpl``
      - ``interrupts/suspendResumeAllInterrupts.h`` (per RTOS),
        ``interrupts/disableEnableAllInterrupts.h``
      - always
    * - ``bspUart``
      - ``bsp/Uart.h``: ``bsp::Uart`` fulfilling ``bsp::UartConcept``
      - always
    * - ``3rdparty/freertos_<core>``, ``threadx``
      - RTOS port for the CPU core
      - always
    * - ``etlImpl``
      - ETL clocks and ``print`` output
      - always
    * - ``unitTest``
      - Host unit-test configuration
      - always
    * - ``bspCan``, ``<x>CanTransceiver``
      - ``can::ICanTransceiver`` through ``can::AbstractCANTransceiver``
      - ``PLATFORM_SUPPORT_CAN``
    * - ``lwipSysArch``, MAC driver
      - lwIP ``sys_arch``, frames for ``IEthernetDriverSystem``
      - ``PLATFORM_SUPPORT_ETHERNET``
    * - ``bspEepromDriver``
      - ``eeprom::IEepromDriver``
      - ``PLATFORM_SUPPORT_STORAGE``
    * - ``bspIo``, ``bspAdc``, PWM
      - GPIO, ADC and PWM used by ``Output``, ``DigitalInput``,
        ``AnalogInput``, ``OutputPwm``
      - ``PLATFORM_SUPPORT_IO``
    * - ``safety/safeBspMcuWatchdog``
      - ``watchdog/Watchdog.h``: ``bsp::Watchdog``
      - ``PLATFORM_SUPPORT_WATCHDOG``
    * - ``hardFaultHandler``
      - Fault handler that dumps the core registers
      - optional

Optional modules are only required if the matching ``PLATFORM_SUPPORT_*`` option is ``ON``
in the board's ``Options.cmake``.

Build System Changes
--------------------

CMake
+++++

.. csv-table::
    :header: "File", "Change"
    :widths: 32, 68

    "``platforms/<mcu>/CMakeLists.txt``", "If ``BUILD_EXECUTABLE`` is ``unitTest``, add only
    ``bsp`` (testable drivers). Otherwise include ``cmake/<chip>.cmake`` selected by a chip
    variable, add the RTOS port matching ``BUILD_TARGET_RTOS``, ``bsp``, ``etlImpl``,
    ``safety`` and ``hardFaultHandler``. Reached through ``platforms/CMakeLists.txt``, which
    adds ``platforms/${OPENBSW_PLATFORM}``."
    "``platforms/<mcu>/cmake/<chip>.cmake``", "Only if the port supports more than one chip
    (``s32k1xx`` has none). Set chip family variables, device define, startup file and
    peripheral variants (for example ``CAN_TYPE``). Fail with ``FATAL_ERROR`` for an unknown
    chip."
    "``platforms/<mcu>/bsp/CMakeLists.txt``", "Add every driver. For unit tests add only
    drivers that build on host. Optionally provide an aggregate ``INTERFACE`` library
    (``socBsp``) for the board."
    "``platforms/<mcu>/unitTest/CMakeLists.txt``", "MCU specific configuration modules for
    the host unit-test build."
    "``CMakeLists.txt`` (root)", "In the ``BUILD_EXECUTABLE STREQUAL ""unitTest""`` section,
    add ``elseif (OPENBSW_PLATFORM STREQUAL ""<mcu>"")`` with
    ``add_subdirectory(platforms/<mcu>/unitTest EXCLUDE_FROM_ALL)`` and one
    ``add_subdirectory`` per driver ``test`` folder."
    "``CMakePresets.json``", "Add ``tests-<mcu>-debug`` and ``tests-<mcu>-release``: inherit
    ``_config-base``, ``BUILD_EXECUTABLE=unitTest``, ``OPENBSW_PLATFORM=<mcu>``,
    ``binaryDir=build/tests/<mcu>/<Config>``. Add matching ``buildPresets`` and
    ``testPresets``."
    "``cmake/toolchains/ArmNoneEabi-common.cmake``", "Only for a new CPU core. The CPU flags
    are fixed to ``-mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard``. Make them selectable,
    for example from ``<chip>.cmake``. A non-Arm core needs its own toolchain file."

Bazel
+++++

.. csv-table::
    :header: "File", "Change"
    :widths: 32, 68

    "``platforms/<mcu>/**/BUILD.bazel``", "One ``cc_library`` per module with
    ``target_compatible_with = [""@platforms//os:none""]`` for target-only code. Use
    ``alias`` with ``select()`` on ``//bazel/config/rtos`` for RTOS specific headers and on
    ``//bazel/platform/constraints/soc:is_<soc>`` for chip variants (for example
    ``bsp_mcu_chip_headers``)."
    "``bazel/platform/constraints/soc/BUILD.bazel``", "Add ``constraint_value(name =
    ""<soc>"")`` and ``config_setting(name = ""is_<soc>"")`` per chip family."
    "``bazel/platform/BUILD.bazel``", "Add platform ``<soc>_unit_test`` with
    ``constraint_values = [soc:<soc>]`` and ``parents = ["":posix_unit_test""]``. The firmware
    platform is added per board (see :ref:`porting_new_board`)."
    "``.bazelrc``", "Add ``build:<soc>_unit_test --platforms=//bazel/platform:<soc>_unit_test``."
    "``bazel/toolchain/arm_none_eabi/gcc/...config.bzl``", "Only for a new CPU core, same
    reason as for CMake."

CI Changes
----------

.. code-block:: text

    openbsw/
    ├── .ci/
    │   └── ~ build.py                     BuildOpTpl for tests-<mcu>-debug / -release
    ├── .github/workflows/
    │   ├── ~ build.yml                    preset matrix
    │   ├── ~ bazel.yml                    unit-test step
    │   └── ~ clang-tidy.yml               (optional)
    └── docker/development/
        └── ~ Dockerfile                   only for a new toolchain

.. csv-table::
    :header: "File", "Change"
    :widths: 32, 68

    "``.ci/build.py``", "Add a ``BuildOpTpl`` per unit-test preset with ``config_cmd``,
    ``build_cmd``, ``test_cmd`` (``ctest --preset ...``), ``platforms=[""linux""]`` and
    ``build_dir=""build/tests/<mcu>/<Config>""``."
    "``.github/workflows/build.yml``", "Add both presets to ``matrix.preset``. Add an
    ``include`` entry per preset with ``platform: linux`` and the config. Add ``exclude``
    entries for compiler or C++ standard combinations that do not build yet."
    "``.github/workflows/bazel.yml``", "Add a step running
    ``bazel test --config=<soc>_unit_test //...`` in the development container."
    "``.github/workflows/clang-tidy.yml``", "Optional. Add ``tests-<mcu>-release`` to
    ``matrix.preset`` and ``<mcu>`` to ``matrix.platform``. Add ``exclude`` entries for the
    combinations with the other platforms."
    "``docker/development/Dockerfile``", "Only if the MCU needs a compiler other than the
    installed ``arm-none-eabi`` gcc and clang."

Firmware build jobs are added with the first board (see :ref:`porting_new_board`).

Steps
-----

Always set up the build system first, then add the drivers one at a time. Every step ends
with a green local build and unit-test run.

#. **Skeleton.** Create ``platforms/<mcu>/CMakeLists.txt``, ``bsp/CMakeLists.txt``,
   ``unitTest/CMakeLists.txt`` and, for several chips, ``cmake/<chip>.cmake``. Add the
   unit-test presets and the root ``CMakeLists.txt`` branch.

   .. code-block:: bash

       cmake --preset tests-<mcu>-debug
       cmake --build --preset tests-<mcu>-debug

#. **CI.** Add the presets to ``.ci/build.py`` and ``build.yml``. Add the SoC constraint, the
   ``<soc>_unit_test`` platform and the ``bazel.yml`` step.

   .. code-block:: bash

       bazel test --config=<soc>_unit_test //...

#. **Vendor code and toolchain.** Add the register headers and startup code to ``bspMcu``.
   Adapt the toolchain flags if the CPU core is new.
#. **Mandatory drivers.** Add ``bspTimer``, ``bspInterruptsImpl``, ``bspUart``, ``bspClock``,
   the reset in ``bspMcu``, ``etlImpl`` and the RTOS port. Add a ``test`` folder for each
   driver that can run on host.
#. **First board.** Continue with :ref:`porting_new_board` to build and run a firmware image.
#. **Optional drivers.** Add CAN, IO, storage, Ethernet and watchdog drivers one at a time,
   each together with its unit tests and the ``PLATFORM_SUPPORT_*`` switch on the board.
