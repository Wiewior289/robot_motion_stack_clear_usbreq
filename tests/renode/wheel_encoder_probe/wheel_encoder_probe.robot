*** Settings ***
Documentation     Production wheel encoder callback/snapshot probe.
Library           RenodeLibrary
Suite Setup       Renode Suite Setup
Suite Teardown    Renode Suite Teardown
Test Setup        Renode Test Setup
Test Teardown     Renode Test Teardown

*** Variables ***
${PLATFORM}      tests/renode/wheel_encoder_probe/stm32f405_wheel_encoder_probe.repl
${ELF}           tests/renode/wheel_encoder_probe/renode_wheel_encoder_probe.elf

*** Test Cases ***
Production Wheel Encoder Capture Callback And Snapshot
    Execute Command    mach create "stm32f405-encoder-probe"
    Execute Command    machine LoadPlatformDescriptionFromFile @${PLATFORM}    machine=stm32f405-encoder-probe
    Execute Command    sysbus LoadELF @${ELF}    machine=stm32f405-encoder-probe
    Execute Command    start    machine=stm32f405-encoder-probe
    Wait For Boot Marker
    Execute Command    pause    machine=stm32f405-encoder-probe
    Read Register    0x20000004    E0010000
    Read Register    0x20000008    00000000
    Read Register    0x2000000C    00000002
    Read Register    0x20000010    00000001
    Read Register    0x20000014    00000002

*** Keywords ***
Wait For Boot Marker
    FOR    ${index}    IN RANGE    20
        Execute Command    emulation RunFor "0.001"    machine=stm32f405-encoder-probe
        ${result}=    Execute Command    sysbus ReadDoubleWord 0x20000004    machine=stm32f405-encoder-probe
        Exit For Loop If    '${result}' != '0x0'
    END
    Should Be Equal    ${result}    0xE0010000
