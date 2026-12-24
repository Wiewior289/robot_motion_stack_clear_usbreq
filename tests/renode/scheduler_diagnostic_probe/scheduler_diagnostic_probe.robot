*** Settings ***
Documentation     Production scheduler and diagnostic ring behavior under startup delay and telemetry saturation.
Suite Setup       Renode Suite Setup
Suite Teardown    Renode Suite Teardown
Test Setup        Run Keywords    Renode Test Setup    AND    Load Scheduler Diagnostic Probe
Test Teardown     Renode Test Teardown
*** Variables ***
${PLATFORM}      ${CURDIR}/stm32f405_scheduler_diagnostic_probe.repl
${ELF}           ${CURDIR}/renode_scheduler_diagnostic_probe.elf
${MACHINE}       stm32f405-scheduler-diagnostic
*** Keywords ***
Load Scheduler Diagnostic Probe
    Execute Command    mach create "${MACHINE}"
    Execute Command    machine LoadPlatformDescription @${PLATFORM}    ${MACHINE}
    Execute Command    sysbus LoadELF @${ELF}    ${MACHINE}
    Start Emulation
    Wait Until Keyword Succeeds    5s    10ms    Probe Should Be Complete
    Execute Command    pause    ${MACHINE}
Probe Should Be Complete
    ${v}=    Execute Command    sysbus ReadDoubleWord 0x20000004    ${MACHINE}
    Should Contain    ${v}    D1A6000F
Read MB
    [Arguments]    ${address}
    ${v}=    Execute Command    sysbus ReadDoubleWord ${address}    ${MACHINE}
    ${m}=    Get Regexp Matches    ${v}    (?i)0x[0-9a-f]+
    Should Not Be Empty    ${m}
    ${n}=    Convert To Integer    ${m}[-1]    16
    RETURN    ${n}
*** Test Cases ***
Production_Scheduler_Startup_Deadline_And_Latched_Overrun
    ${result}=    Read MB    0x20000004
    Should Be Equal As Integers    ${result}    0xD1A6000F
    ${drops}=    Read MB    0x20000010
    ${count}=    Read MB    0x20000014
    ${overflow}=    Read MB    0x20000018
    Should Be Equal As Integers    ${drops}    1
    Should Be Equal As Integers    ${count}    128
    Should Be Equal As Integers    ${overflow}    1
