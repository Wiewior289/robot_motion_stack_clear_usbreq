*** Settings ***
Documentation     Production wheel encoder callback/snapshot probe.
Suite Setup       Renode Suite Setup
Suite Teardown    Renode Suite Teardown
Test Setup        Run Keywords    Renode Test Setup    AND    Load STM32F405 Wheel Encoder Probe
Test Teardown     Renode Test Teardown

*** Variables ***
${PLATFORM}      ${CURDIR}/stm32f405_wheel_encoder_probe.repl
${ELF}           ${CURDIR}/renode_wheel_encoder_probe.elf
${MACHINE}       stm32f405-encoder-probe

*** Keywords ***
Load STM32F405 Wheel Encoder Probe
    Execute Command    mach create "${MACHINE}"
    Execute Command    machine LoadPlatformDescription @${PLATFORM}    ${MACHINE}
    Execute Command    sysbus LoadELF @${ELF}    ${MACHINE}
    Start Emulation
    Wait Until Keyword Succeeds    5s    10ms    Probe Boot Marker Should Be Present
    Execute Command    pause    ${MACHINE}

Probe Boot Marker Should Be Present
    ${boot}=    Execute Command    sysbus ReadDoubleWord 0x20000004    ${MACHINE}
    Should Contain    ${boot}    E0010000

Read Register
    [Arguments]    ${address}    ${expected}
    ${value}=    Execute Command    sysbus ReadDoubleWord ${address}    ${MACHINE}
    Should Contain    ${value}    ${expected}

*** Test Cases ***
Production Wheel Encoder Capture Callback And Snapshot
    Read Register    0x20000004    E0010000
    Read Register    0x20000008    00000000
    Read Register    0x2000000C    00000002
    Read Register    0x20000010    00000001
    Read Register    0x20000014    00000004
