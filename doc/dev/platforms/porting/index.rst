..
   *******************************************************************************
   Copyright (c) 2026 Accenture

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

.. _porting_new_platform:

Porting to a New Platform
=========================

Overview
--------

OpenBSW is structured in three layers. Porting means providing a new **Platforms (BSP)**
layer. The Application and BSW layers stay unchanged.

.. image:: ../../images/stackStructure.drawio.png
    :scale: 100%
    :align: center

The Platforms layer is split into two parts with their own folders:

.. uml::
    :scale: 100%

    skinparam shadowing false
    skinparam packageStyle rectangle
    skinparam defaultTextAlignment center

    rectangle APP #BBDEFB [
    **Application Layer**
    executables/referenceApp/application, configuration, ...
    ]
    rectangle BSW #BBDEFB [
    **BSW Layer**
    libs/bsw, libs/bsp, libs/safety, libs/3rdparty
    ]
    package "**Platforms (BSP Layer)**" as PL {
      rectangle BRD #FFE0B2 [
      **Board port**
      executables/referenceApp/platforms/<board>
      ----
      main, StaticBsp, systems, linker script,
      pin and peripheral configuration, Options.cmake
      ]
      rectangle MCU #C8E6C9 [
      **MCU port**
      platforms/<mcu>
      ----
      drivers, RTOS port, startup,
      vendor headers, etlImpl
      ]
    }

    APP -down-> BSW
    BSW -down-> PL
    BRD -right-> MCU : uses

- **MCU port**: implements the BSW interfaces for one chip family. Every board with this MCU
  reuses it. See :ref:`porting_new_mcu`.
- **Board port**: instantiates and configures the MCU drivers for one board and selects the
  features. It requires an MCU port. See :ref:`porting_new_board`.

BSW Layer Interfaces
--------------------

The BSW layer defines the interfaces that the Platforms layer implements. The diagram shows
which BSW modules use which interface.

.. uml::
    :scale: 100%

    skinparam shadowing false
    skinparam packageStyle rectangle
    skinparam interface {
      BackgroundColor #FFFFFF
    }

    package "BSW Layer" #BBDEFB {
      [async\n(asyncFreeRtos, asyncThreadX)] as ASYNC
      [timer, time] as TIMER
      [util / logger / console] as UTIL
      [bspCharInputOutput] as CIO
      [cpp2can, docan] as CAN
      [cpp2ethernet, lwipSocket, doip] as ETH
      [storage] as STO
      [bspInputManager, bspOutputManager,\nbspOutputPwm] as IO
      [safety] as SAF
      [etl] as ETL
    }

    package "Platforms Layer" {
      () "RTOS port" as I_OS
      () "interrupts/\nsuspendResumeAllInterrupts.h" as I_IRQ
      () "bsp/timer/SystemTimer.h" as I_TIME
      () "util/stream/BspStubs.h" as I_STD
      () "bsp/Uart.h" as I_UART
      () "can::ICanTransceiver" as I_CAN
      () "IEthernetDriverSystem,\nlwIP sys_arch" as I_ETH
      () "eeprom::IEepromDriver" as I_EEP
      () "Output, DigitalInput,\nAnalogInput, OutputPwm" as I_IO
      () "bsp::Watchdog" as I_WDG
      () "etlImpl" as I_ETL
    }

    ASYNC --> I_OS
    ASYNC --> I_IRQ
    TIMER --> I_TIME
    CAN --> I_TIME
    UTIL --> I_STD
    CIO --> I_UART
    CAN ..> I_CAN
    ETH ..> I_ETH
    STO ..> I_EEP
    IO ..> I_IO
    SAF ..> I_WDG
    ETL --> I_ETL

Solid lines are needed by every port. Dashed lines are only needed if the matching
``PLATFORM_SUPPORT_*`` feature is enabled.

The following table shows which part of the Platforms layer implements each interface.
Optional interfaces are only required if the matching ``PLATFORM_SUPPORT_*`` option is ``ON``
in the board's ``Options.cmake``.

.. list-table::
    :header-rows: 1
    :widths: 25 25 30 20

    * - Interface (BSW layer)
      - MCU Port
      - Board Port
      - Required
    * - RTOS port
      - FreeRTOS / ThreadX core port
      - ``FreeRtosPlatformConfig.h``, OS hooks
      - always
    * - ``suspendResumeAllInterrupts.h``
      - ``bspInterruptsImpl``
      - \-
      - always
    * - ``SystemTimer.h``
      - ``bspTimer``
      - \- (``s32k148evb``: ``bspConfiguration/.../SystemTimer.cpp``)
      - always
    * - ``bsp/Uart.h``
      - ``bspUart``
      - ``UartConfig``
      - always
    * - ``BspStubs.h`` (stdio)
      - \-
      - ``bspConfiguration/.../stdIo.cpp``
      - always
    * - ``softwareSystemReset.h``
      - ``bspMcu``
      - \-
      - always
    * - Startup, vector table
      - ``bspMcu`` startup code
      - linker script, early init hook (``s32k148evb``: also the startup code)
      - always
    * - ``etlImpl``
      - ``etlImpl``
      - \-
      - always
    * - Platform callouts
      - \-
      - ``main``, ``platformLifecycleAdd``, ``getStaticBsp``, ``setupApplicationsIsr``
      - always
    * - ``can::ICanTransceiver``
      - CAN driver and transceiver
      - ``CanSystem``, ``getCanSystem``, ``canConfiguration.h``
      - ``PLATFORM_SUPPORT_CAN``
    * - ``IEthernetDriverSystem``
      - MAC driver, ``lwipSysArch``
      - PHY, ``ethConfig.h``
      - ``PLATFORM_SUPPORT_ETHERNET``
    * - ``eeprom::IEepromDriver``
      - ``bspEepromDriver``
      - ``StaticBsp::getEepromDriver()``
      - ``PLATFORM_SUPPORT_STORAGE``
    * - ``Output``, ``DigitalInput`` ...
      - ``bspIo``, ``bspAdc``, PWM
      - IO tables
      - ``PLATFORM_SUPPORT_IO``
    * - ``bsp::Watchdog``
      - ``safeBspMcuWatchdog``
      - timeout
      - ``PLATFORM_SUPPORT_WATCHDOG``
    * - MPU, ROM check
      - MPU driver
      - memory regions in linker script
      - ``PLATFORM_SUPPORT_MPU``, ``PLATFORM_SUPPORT_ROM_CHECK``

Porting Steps
-------------

To port a new platform, first create the file structure and the build system files. Then port
the MCU and finally the specific board.

.. uml::
    :scale: 100%

    skinparam shadowing false
    |MCU port|
    start
    :Build system skeleton
    (CMake, Bazel, presets);
    :Unit-test preset + CI job;
    :Mandatory drivers
    (timer, interrupts, UART, reset, RTOS port);
    |Board port|
    :Board skeleton, all gates OFF
    (Options.cmake, main, linker script);
    :Board preset + CI build job;
    :Bring-up on hardware
    (console prints);
    repeat
      |MCU port|
      :Optional driver (CAN, IO, ...);
      |Board port|
      :Enable PLATFORM_SUPPORT_<X>;
    repeat while (more features?)
    stop

The first board is developed together with its MCU port. Further boards with the same MCU
only need a board port.

.. toctree::
    :maxdepth: 1

    mcu
    board
