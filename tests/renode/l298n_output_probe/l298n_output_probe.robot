*** Settings ***
Documentation     STM32F405 L298N output-register smoke tests. Checks MMIO state, not analog PWM waveforms or motor physics.
Suite Setup       Renode Suite Setup
Suite Teardown    Renode Suite Teardown
Test Setup        Run Keywords    Renode Test Setup    AND    Load STM32F405 Output Probe
Test Teardown     Renode Test Teardown

*** Variables ***
${ELF}             ${CURDIR}/renode_output_probe.elf
${MACHINE}         stm32f405-probe

*** Keywords ***
Load STM32F405 Output Probe
    # Give the machine a stable name. Every machine-scoped monitor command below
    # also passes this name to Execute Command, avoiding implicit monitor context.
    Execute Command    mach create "${MACHINE}"
    Execute Command    machine LoadPlatformDescription @${CURDIR}/stm32f405_output_probe.repl    ${MACHINE}
    Execute Command    sysbus LoadELF @${ELF}    ${MACHINE}
    # Start once, then wait for the firmware's boot marker before pausing.
    # This proves the CPU executed the reset handler and completed GPIO/timer setup.
    Start Emulation
    Wait Until Keyword Succeeds    5s    10ms    Probe Boot Marker Should Be Present
    Execute Command    pause    ${MACHINE}

Probe Boot Marker Should Be Present
    ${boot}=    Execute Command    sysbus ReadDoubleWord 0x20000004    ${MACHINE}
    Should Contain    ${boot}    B0070001

Advance Probe Emulation
    # Keep the already-started emulation paused between bounded virtual-time steps.
    Execute Command    emulation RunFor "0.001"
    ${started}=    Execute Command    emulation IsStarted
    Should Contain    ${started}    False

Issue Command And Check Result
    [Arguments]    ${command}    ${expected}
    Execute Command    sysbus WriteDoubleWord 0x20000000 ${command}    ${MACHINE}
    Advance Probe Emulation
    ${result}=    Execute Command    sysbus ReadDoubleWord 0x20000004    ${MACHINE}
    Should Contain    ${result}    ${expected}

Read Register
    [Arguments]    ${address}    ${expected}
    ${value}=    Execute Command    sysbus ReadDoubleWord ${address}    ${MACHINE}
    Should Contain    ${value}    ${expected}

*** Test Cases ***
L298N Output Register Sequence
    Issue Command And Check Result    1    B0070002
    Read Register    0x40020414    00000000
    Read Register    0x40010034    00000000
    Read Register    0x40000438    00000000
    Read Register    0x40010020    00000000
    Read Register    0x40000420    00000000

    Issue Command And Check Result    2    B0070003
    Read Register    0x40020414    00005000
    Read Register    0x40010034    000000C8
    Read Register    0x40000438    000000C8
    Read Register    0x40010020    00000001
    Read Register    0x40000420    00000010

    Issue Command And Check Result    3    B0070004
    Read Register    0x40020414    0000A000
    Read Register    0x40010034    000000C8
    Read Register    0x40000438    000000C8

    Issue Command And Check Result    4    B0070005
    Read Register    0x40020414    00000000
    Read Register    0x40010034    00000000
    Read Register    0x40000438    00000000
    Read Register    0x40010020    00000000
    Read Register    0x40000420    00000000
