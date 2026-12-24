*** Settings ***
Documentation     Captures every production diagnostic ring Push attempt in a separate Renode FMC recorder; correlates accepted/dropped records with production scheduler calls and exports CSV.
Library           OperatingSystem
Suite Setup       Renode Suite Setup
Suite Teardown    Renode Suite Teardown
Test Setup        Run Keywords    Renode Test Setup    AND    Load Dual Diagnostic Probe
Test Teardown     Renode Test Teardown

*** Variables ***
\${PLATFORM}      \${CURDIR}/stm32f405_dual_diagnostic_probe.repl
\${ELF}           \${CURDIR}/renode_dual_diagnostic_probe.elf
\${MACHINE}       stm32f405-dual-diagnostic-probe

*** Keywords ***
Load Dual Diagnostic Probe
    Execute Command    mach create "\${MACHINE}"
    Execute Command    machine LoadPlatformDescription @\${PLATFORM}    \${MACHINE}
    Execute Command    sysbus LoadELF @\${ELF}    \${MACHINE}
    Start Emulation
    Wait Until Keyword Succeeds    5s    10ms    Probe Should Be Complete
    Execute Command    pause    \${MACHINE}

Probe Should Be Complete
    \${marker}=    Read Mailbox    0x20000004
    Should Be Equal As Integers    \${marker}    3517317122

Read Mailbox
    [Arguments]    \${address}
    \${value}=    Execute Command    sysbus ReadDoubleWord \${address}    \${MACHINE}
    \${matches}=    Get Regexp Matches    \${value}    (?i)0x[0-9a-f]+
    Should Not Be Empty    \${matches}    No hexadecimal register value in: \${value}
    \${number}=    Convert To Integer    \${matches}[-1]    16
    RETURN    \${number}

*** Test Cases ***
Dual_Recorder_Captures_All_Pushes_And_Exports_Complete_CSV
    \${marker}=          Read Mailbox    0x20000004
    \${sched_result}=    Read Mailbox    0x20000008
    \${lateness}=        Read Mailbox    0x2000000C
    \${latched}=         Read Mailbox    0x20000010
    \${missed}=          Read Mailbox    0x20000014
    \${ring_count}=      Read Mailbox    0x20000018
    \${ring_drops}=      Read Mailbox    0x2000001C
    \${next_sequence}=   Read Mailbox    0x20000020
    \${capture_count}=   Read Mailbox    0x20000024
    \${diag_calls}=      Read Mailbox    0x20000028
    \${diag_accepted}=   Read Mailbox    0x2000002C
    \${diag_dropped}=    Read Mailbox    0x20000030
    \${capture_overflow}= Read Mailbox   0x20000034
    \${first_sequence}=  Read Mailbox    0x20000038
    \${last_sequence}=   Read Mailbox    0x2000003C
    \${response_length}= Read Mailbox    0x20000040
    \${failures}=        Read Mailbox    0x20000044
    \${scheduler_init}=  Read Mailbox    0x20000048
    \${scheduler_poll}=  Read Mailbox    0x2000004C
    \${scheduler_done}=  Read Mailbox    0x20000050

    Should Be Equal As Integers    \${marker}             3517317122
    Should Be Equal As Integers    \${sched_result}       2
    Should Be Equal As Integers    \${lateness}           442
    Should Be Equal As Integers    \${latched}            1
    Should Be Equal As Integers    \${missed}             1
    Should Be Equal As Integers    \${ring_count}         121
    Should Be Equal As Integers    \${ring_drops}         55
    Should Be Equal As Integers    \${next_sequence}      185
    Should Be Equal As Integers    \${capture_count}      188
    Should Be Equal As Integers    \${diag_calls}         184
    Should Be Equal As Integers    \${diag_accepted}      129
    Should Be Equal As Integers    \${diag_dropped}       55
    Should Be Equal As Integers    \${capture_overflow}   0
    Should Be Equal As Integers    \${first_sequence}     1
    Should Be Equal As Integers    \${last_sequence}      184
    Should Be Equal As Integers    \${response_length}    288
    Should Be Equal As Integers    \${failures}           0
    Should Be Equal As Integers    \${scheduler_init}     1
    Should Be Equal As Integers    \${scheduler_poll}     2
    Should Be Equal As Integers    \${scheduler_done}     1

    # Export the virtual FMC recorder after the CPU is paused.
    Execute Command    include @\${CURDIR}/export_dual_diagnostic_capture.py    \${MACHINE}
    Execute Command    export_dual_diagnostic_capture @\${CURDIR}/artifacts/dual_diagnostic_capture.csv @\${CURDIR}/artifacts/dual_diagnostic_capture.bin @\${CURDIR}/artifacts/dual_diagnostic_capture_manifest.txt    \${MACHINE}

    \${csv_size}=    Get File Size    \${CURDIR}/artifacts/dual_diagnostic_capture.csv
    Should Be True    \${csv_size} > 5000
    \${csv}=    Get File    \${CURDIR}/artifacts/dual_diagnostic_capture.csv
    Should Contain    \${csv}    SESSION_CHANGE
    Should Contain    \${csv}    HEARTBEAT_STATE
    Should Contain    \${csv}    MOTION_COMMAND_RESULT
    Should Contain    \${csv}    SCHEDULER_OVERRUN
    Should Contain    \${csv}    DIAGNOSTIC_PUSH
    \${manifest}=    Get File    \${CURDIR}/artifacts/dual_diagnostic_capture_manifest.txt
    Should Contain    \${manifest}    captured_records=188
    Should Contain    \${manifest}    diagnostic_push_dropped_by_production_ring=55
    Should Contain    \${manifest}    recorder_overflow_records=0
