*** Settings ***
Documentation     Production adapter + L298N service fed by modeled TIM5 GPIO captures.
Suite Setup       Renode Suite Setup
Suite Teardown    Renode Suite Teardown
Test Setup        Run Keywords    Renode Test Setup    AND    Load Traction Integration Probe
Test Teardown     Renode Test Teardown
*** Variables ***
${PLATFORM}      ${CURDIR}/stm32f405_traction_integration_probe.repl
${ELF}           ${CURDIR}/renode_traction_integration_probe.elf
${MACHINE}       stm32f405-traction-integration
*** Keywords ***
Load Traction Integration Probe
    Execute Command    mach create "${MACHINE}"
    Execute Command    machine LoadPlatformDescription @${PLATFORM}    ${MACHINE}
    Execute Command    sysbus LoadELF @${ELF}    ${MACHINE}
    Start Emulation
    Wait Until Keyword Succeeds    5s    10ms    Probe Boot Should Be Complete
    Execute Command    pause    ${MACHINE}
Probe Boot Should Be Complete
    ${v}=    Execute Command    sysbus ReadDoubleWord 0x20000004    ${MACHINE}
    Should Contain    ${v}    E0030000
Read MB
    [Arguments]    ${a}
    ${v}=    Execute Command    sysbus ReadDoubleWord ${a}    ${MACHINE}
    ${m}=    Get Regexp Matches    ${v}    (?i)0x[0-9a-f]+
    Should Not Be Empty    ${m}
    ${n}=    Convert To Integer    ${m}[-1]    16
    RETURN    ${n}
Advance
    [Arguments]    ${seconds}
    Execute Command    emulation RunFor "${seconds}"    ${MACHINE}
Drive Falling
    [Arguments]    ${pin}
    Execute Command    sysbus.gpioPortA OnGPIO ${pin} true    ${MACHINE}
    Advance    0.000100
    Execute Command    sysbus.gpioPortA OnGPIO ${pin} false    ${MACHINE}
    Advance    0.003000
*** Test Cases ***
Production_Traction_Service_Startup_Shared_Handoff_And_Fault
    ${left_ccr0}=    Read MB    0x20000050
    ${right_ccr0}=    Read MB    0x20000054
    Should Be Equal As Integers    ${left_ccr0}    0
    Should Be Equal As Integers    ${right_ccr0}   0
    Advance    0.010000
    ${left_mode}=    Read MB    0x20000038
    ${right_mode}=   Read MB    0x2000003C
    ${left_cmd}=     Read MB    0x20000048
    ${right_cmd}=    Read MB    0x2000004C
    Should Be Equal As Integers    ${left_mode}     1
    Should Be Equal As Integers    ${right_mode}    1
    Should Be Equal As Integers    ${left_cmd}      200
    Should Be Equal As Integers    ${right_cmd}     200
    Drive Falling    0
    Drive Falling    0
    Advance    0.003000
    ${left_status}=    Read MB    0x20000030
    ${right_status}=   Read MB    0x20000034
    ${handoff_early}=  Read MB    0x2000005C
    Should Be Equal As Integers    ${left_status}    3
    Should Not Be Equal As Integers    ${right_status}    3
    Should Be Equal As Integers    ${handoff_early}    0
    Drive Falling    1
    Drive Falling    1
    Advance    0.005000
    ${handoff}=    Read MB    0x2000005C
    ${left_mode2}=    Read MB    0x20000038
    ${right_mode2}=   Read MB    0x2000003C
    Should Be Equal As Integers    ${handoff}    1
    Should Be Equal As Integers    ${left_mode2}    2
    Should Be Equal As Integers    ${right_mode2}   2
    Advance    0.110000
    ${fault}=    Read MB    0x20000060
    ${left_command}=    Read MB    0x20000048
    ${right_command}=   Read MB    0x2000004C
    ${left_pwm}=    Read MB    0x20000050
    ${right_pwm}=   Read MB    0x20000054
    Should Be Equal As Integers    ${fault}    1
    Should Be Equal As Integers    ${left_command}    0
    Should Be Equal As Integers    ${right_command}   0
    Should Be Equal As Integers    ${left_pwm}    0
    Should Be Equal As Integers    ${right_pwm}   0
