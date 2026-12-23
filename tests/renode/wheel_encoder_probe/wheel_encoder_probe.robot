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
    Wait Until Keyword Succeeds    5s    10ms    Probe Execution Should Be Complete
    Execute Command    pause    ${MACHINE}

Probe Execution Should Be Complete
    ${result}=    Execute Command    sysbus ReadDoubleWord 0x20000004    ${MACHINE}
    Should Match Regexp    ${result}    .*E001(0000|FFFF).*

Read Register
    [Arguments]    ${address}    ${expected}
    ${value}=    Execute Command    sysbus ReadDoubleWord ${address}    ${MACHINE}
    Should Contain    ${value}    ${expected}

Assert Probe Passed
    ${result}=    Execute Command    sysbus ReadDoubleWord 0x20000004    ${MACHINE}
    ${failures}=    Execute Command    sysbus ReadDoubleWord 0x20000008    ${MACHINE}
    ${starts}=    Execute Command    sysbus ReadDoubleWord 0x2000000C    ${MACHINE}
    ${stops}=    Execute Command    sysbus ReadDoubleWord 0x20000010    ${MACHINE}
    ${irq}=    Execute Command    sysbus ReadDoubleWord 0x20000014    ${MACHINE}
    Run Keyword If    'E001FFFF' in '${result}'    Fail    Probe assertion count=${failures}; start_calls=${starts}; stop_calls=${stops}; irq_mask_ops=${irq}; result=${result}
    Should Contain    ${result}    E0010000
    Should Contain    ${failures}    00000000

*** Test Cases ***
Production Wheel Encoder Capture Callback And Snapshot
    Assert Probe Passed
    Read Register    0x2000000C    00000002
    Read Register    0x20000010    00000001
    Read Register    0x20000014    00000005
