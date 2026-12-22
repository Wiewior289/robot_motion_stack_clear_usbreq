*** Settings ***
Documentation     STM32F405 L298N output-register smoke tests. This suite checks MMIO state, not analog PWM waveforms or motor physics.
Library           RenodeLibrary
Suite Setup       Start STM32F405 Output Probe
Suite Teardown    Execute Command    pause

*** Variables ***
${ELF}           ${CURDIR}/renode_output_probe.elf
${MAILBOX_CMD}   0x20000000
${MAILBOX_STATUS}  0x20000004

*** Keywords ***
Start STM32F405 Output Probe
    Execute Command    mach create
    Execute Command    machine LoadPlatformDescription @${CURDIR}/stm32f405_output_probe.repl
    Execute Command    sysbus LoadELF @${ELF}
    Start Emulation
    Wait For Peripheral    sysbus
    Wait For Line On Uart    sysbus.usart1    RENODE_OUTPUT_PROBE_READY    timeout=1

Write Probe Command
    [Arguments]    ${command}    ${expected}
    Execute Command    sysbus WriteDoubleWord ${MAILBOX_CMD} ${command}
    Wait For Value    sysbus    ${MAILBOX_STATUS}    ${expected}    timeout=1

Read Register
    [Arguments]    ${address}
    ${value}=    Execute Command    sysbus ReadDoubleWord ${address}
    RETURN    ${value}

*** Test Cases ***
Safe Initialization Leaves Direction And PWM Disabled
    Write Probe Command    1    0xB0070002
    ${odr}=    Read Register    0x40020414
    Should Be Equal As Integers    ${odr}    0
    ${ccr1}=    Read Register    0x40010034
    ${ccr2}=    Read Register    0x40000438
    Should Be Equal As Integers    ${ccr1}    0
    Should Be Equal As Integers    ${ccr2}    0
    ${ccer1}=    Read Register    0x40010020
    ${ccer3}=    Read Register    0x40000420
    Should Be Equal As Integers    ${ccer1}    0
    Should Be Equal As Integers    ${ccer3}    0

Forward Command Sets Direction And Both PWM Compares
    Write Probe Command    2    0xB0070003
    ${odr}=    Read Register    0x40020414
    Should Be Equal As Integers    ${odr}    0x5000
    ${ccr1}=    Read Register    0x40010034
    ${ccr2}=    Read Register    0x40000438
    Should Be Equal As Integers    ${ccr1}    200
    Should Be Equal As Integers    ${ccr2}    200
    ${ccer1}=    Read Register    0x40010020
    ${ccer3}=    Read Register    0x40000420
    Should Be Equal As Integers    ${ccer1}    1
    Should Be Equal As Integers    ${ccer3}    0x10

Reverse Command Changes Polarity Only After Duty Is Cleared
    Write Probe Command    3    0xB0070004
    ${odr}=    Read Register    0x40020414
    Should Be Equal As Integers    ${odr}    0xA000
    ${ccr1}=    Read Register    0x40010034
    ${ccr2}=    Read Register    0x40000438
    Should Be Equal As Integers    ${ccr1}    200
    Should Be Equal As Integers    ${ccr2}    200

Stop Clears PWM And Direction
    Write Probe Command    4    0xB0070005
    ${odr}=    Read Register    0x40020414
    ${ccr1}=    Read Register    0x40010034
    ${ccr2}=    Read Register    0x40000438
    ${ccer1}=    Read Register    0x40010020
    ${ccer3}=    Read Register    0x40000420
    Should Be Equal As Integers    ${odr}    0
    Should Be Equal As Integers    ${ccr1}    0
    Should Be Equal As Integers    ${ccr2}    0
    Should Be Equal As Integers    ${ccer1}    0
    Should Be Equal As Integers    ${ccer3}    0
