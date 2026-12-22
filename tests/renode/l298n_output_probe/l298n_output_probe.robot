*** Settings ***
Documentation     Executes production L298N/PWM C modules against a narrow Renode MMIO-backed HAL shim. Checks register state, not analog waveforms or motor physics.
Suite Setup       Renode Suite Setup
Suite Teardown    Renode Suite Teardown
Test Setup        Run Keywords    Renode Test Setup    AND    Load STM32F405 Output Probe
Test Teardown     Renode Test Teardown

*** Variables ***
${ELF}             ${CURDIR}/renode_output_probe.elf
${MACHINE}         stm32f405-probe

*** Keywords ***
Load STM32F405 Output Probe
    Execute Command    mach create "${MACHINE}"
    Execute Command    machine LoadPlatformDescription @${CURDIR}/stm32f405_output_probe.repl    ${MACHINE}
    Execute Command    sysbus LoadELF @${ELF}    ${MACHINE}
    Start Emulation
    Wait Until Keyword Succeeds    5s    10ms    Probe Boot Marker Should Be Present
    Execute Command    pause    ${MACHINE}

Probe Boot Marker Should Be Present
    ${boot}=    Execute Command    sysbus ReadDoubleWord 0x20000004    ${MACHINE}
    Should Contain    ${boot}    B0070001

Advance Probe Emulation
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
Production L298N Driver Register Sequence
    Execute Command    sysbus WriteDoubleWord 0x20000000 1    ${MACHINE}
    Advance Probe Emulation

    # PWM init status enum: OK=0. Fail here before any subsequent command can
    # run against a drive object whose initialization failed.
    ${tim1_arr}=    Execute Command    sysbus ReadDoubleWord 0x20000008    ${MACHINE}
    ${tim3_arr}=    Execute Command    sysbus ReadDoubleWord 0x2000000C    ${MACHINE}
    ${left_pwm_init}=    Execute Command    sysbus ReadDoubleWord 0x20000010    ${MACHINE}
    ${right_pwm_init}=    Execute Command    sysbus ReadDoubleWord 0x20000014    ${MACHINE}
    Log    TIM1 ARR observed by probe: ${tim1_arr}
    Log    TIM3 ARR observed by probe: ${tim3_arr}
    Log    Left RobotStm32PwmOutput_Init status: ${left_pwm_init}
    Log    Right RobotStm32PwmOutput_Init status: ${right_pwm_init}
    Should Contain    ${tim1_arr}    000003E7
    Should Contain    ${tim3_arr}    000003E7
    Should Contain    ${left_pwm_init}    00000000
    Should Contain    ${right_pwm_init}    00000000
    Read Register    0x20000004    B0070002
    Read Register    0x40020414    00000000
    Read Register    0x40010034    00000000
    Read Register    0x40000438    00000000
    Read Register    0x40010020    00000001
    Read Register    0x40000420    00000010

    Issue Command And Check Result    2    B0070003
    Read Register    0x40020414    00005000
    Read Register    0x40010034    000000C8
    Read Register    0x40000438    000000C8

    Issue Command And Check Result    3    B0070004
    Read Register    0x40020414    0000A000
    Read Register    0x40010034    000000C8
    Read Register    0x40000438    000000C8

    # BAD_DUTY=6 must be rejected without changing the active reverse output.
    Issue Command And Check Result    6    B0070007
    Read Register    0x40020414    0000A000
    Read Register    0x40010034    000000C8

    # BRAKE=4 drives both direction inputs high and clears both PWM compares.
    Issue Command And Check Result    4    B0070005
    Read Register    0x40020414    0000F000
    Read Register    0x40010034    00000000
    Read Register    0x40000438    00000000

    # STOP=5 coasts the bridge and clears direction/PWM outputs.
    Issue Command And Check Result    5    B0070006
    Read Register    0x40020414    00000000
    Read Register    0x40010034    00000000
    Read Register    0x40000438    00000000
