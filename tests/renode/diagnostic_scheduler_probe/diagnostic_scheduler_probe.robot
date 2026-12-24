*** Settings ***
Documentation     Reproduces the 2026-12-23 CSV scheduler lateness and pre-recorder diagnostic ring overflow using production modules.
Suite Setup       Renode Suite Setup
Suite Teardown    Renode Suite Teardown
Test Setup        Run Keywords    Renode Test Setup    AND    Load Diagnostic Scheduler Probe
Test Teardown     Renode Test Teardown

*** Variables ***
${PLATFORM}      ${CURDIR}/stm32f405_diagnostic_scheduler_probe.repl
${ELF}           ${CURDIR}/renode_diagnostic_scheduler_probe.elf
${MACHINE}       stm32f405-diagnostic-scheduler-probe

*** Keywords ***
Load Diagnostic Scheduler Probe
    Execute Command    mach create "${MACHINE}"
    Execute Command    machine LoadPlatformDescription @${PLATFORM}    ${MACHINE}
    Execute Command    sysbus LoadELF @${ELF}    ${MACHINE}
    Start Emulation
    Wait Until Keyword Succeeds    5s    10ms    Probe Should Be Complete
    Execute Command    pause    ${MACHINE}

Probe Should Be Complete
    ${marker}=    Read Mailbox    0x20000004
    Should Be Equal As Integers    ${marker}    3517317122

Read Mailbox
    [Arguments]    ${address}
    ${value}=    Execute Command    sysbus ReadDoubleWord ${address}    ${MACHINE}
    ${matches}=    Get Regexp Matches    ${value}    (?i)0x[0-9a-f]+
    Should Not Be Empty    ${matches}    No hexadecimal register value in: ${value}
    ${number}=    Convert To Integer    ${matches}[-1]    16
    RETURN    ${number}

*** Test Cases ***
Reproduce_CSV_Scheduler_Overrun_And_PreRecorder_Ring_Overflow
    ${marker}=        Read Mailbox    0x20000004
    ${sched_result}=  Read Mailbox    0x20000008
    ${lateness}=      Read Mailbox    0x2000000C
    ${latched}=       Read Mailbox    0x20000010
    ${missed}=        Read Mailbox    0x20000014
    ${accepted}=      Read Mailbox    0x20000018
    ${rejected}=      Read Mailbox    0x2000001C
    ${drops}=         Read Mailbox    0x20000020
    ${count}=         Read Mailbox    0x20000024
    ${first_after_gap}=    Read Mailbox    0x20000028
    ${response_len}=  Read Mailbox    0x2000002C
    ${failures}=      Read Mailbox    0x20000030

    Should Be Equal As Integers    ${marker}             3517317122
    Should Be Equal As Integers    ${sched_result}       2
    Should Be Equal As Integers    ${lateness}           442
    Should Be Equal As Integers    ${latched}            1
    Should Be Equal As Integers    ${missed}             1
    Should Be Equal As Integers    ${accepted}           128
    Should Be Equal As Integers    ${rejected}           55
    Should Be Equal As Integers    ${drops}              55
    Should Be Equal As Integers    ${count}              121
    Should Be Equal As Integers    ${first_after_gap}    184
    Should Be Equal As Integers    ${response_len}       288
    Should Be Equal As Integers    ${failures}           0
