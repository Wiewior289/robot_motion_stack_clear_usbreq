*** Settings ***
Documentation     Renode TIM5 GPIO capture through STM32CubeF4 HAL, NVIC and production ISR/callback.
Suite Setup       Renode Suite Setup
Suite Teardown    Renode Suite Teardown
Test Setup        Run Keywords    Renode Test Setup    AND    Load STM32F405 TIM5 IRQ Probe
Test Teardown     Renode Test Teardown

*** Variables ***
\${PLATFORM}      \${CURDIR}/stm32f405_tim5_irq_probe.repl
\${ELF}           \${CURDIR}/renode_tim5_irq_probe.elf
\${MACHINE}       stm32f405-tim5-irq-probe

*** Keywords ***
Load STM32F405 TIM5 IRQ Probe
    Execute Command    mach create "\${MACHINE}"
    Execute Command    machine LoadPlatformDescription @\${PLATFORM}    \${MACHINE}
    Execute Command    sysbus LoadELF @\${ELF}    \${MACHINE}
    Start Emulation
    Wait Until Keyword Succeeds    5s    10ms    Probe Boot Should Be Complete
    Execute Command    pause    \${MACHINE}

Probe Boot Should Be Complete
    \${result}=    Execute Command    sysbus ReadDoubleWord 0x20000004    \${MACHINE}
    Should Contain    \${result}    E0020001

Run Capture Window
    Execute Command    emulation RunFor "0.000100"    \${MACHINE}

Read Mailbox
    [Arguments]    \${address}
    \${value}=    Execute Command    sysbus ReadDoubleWord \${address}    \${MACHINE}
    \${matches}=    Get Regexp Matches    \${value}    (?i)0x[0-9a-f]+
    Should Not Be Empty    \${matches}    No hexadecimal register value in: \${value}
    \${number}=    Convert To Integer    \${matches}[-1]    16
    RETURN    \${number}

Drive Falling Edge
    [Arguments]    \${pin}
    Execute Command    sysbus.gpioPortA OnGPIO \${pin} true    \${MACHINE}
    Run Capture Window
    Execute Command    sysbus.gpioPortA OnGPIO \${pin} false    \${MACHINE}
    Run Capture Window

*** Test Cases ***
PA0_PA1_TIM5_Input_Capture_NVIC_Production_ISR_And_Cube_HAL
    # The boot path must have started both channels using the vendor HAL.
    \${moder}=       Read Mailbox    0x20000010
    \${afrl}=        Read Mailbox    0x20000014
    \${psc}=         Read Mailbox    0x20000018
    \${ccmr1}=       Read Mailbox    0x2000001C
    \${dier}=        Read Mailbox    0x20000044
    \${ccer}=        Read Mailbox    0x20000048
    \${cr1}=         Read Mailbox    0x2000004C
    \${iser1}=       Read Mailbox    0x20000050
    \${ch1_state}=   Read Mailbox    0x20000038
    \${ch2_state}=   Read Mailbox    0x20000054
    \${moder_low}=   Evaluate    \${moder} & 0xF
    \${afrl_low}=    Evaluate    \${afrl} & 0xFF
    \${ccmr1_low}=   Evaluate    \${ccmr1} & 0x303
    \${dier_low}=    Evaluate    \${dier} & 0x6
    \${ccer_low}=    Evaluate    \${ccer} & 0x33
    \${cr1_low}=     Evaluate    \${cr1} & 0x1
    \${tim5_nvic}=   Evaluate    \${iser1} & 0x40000
    Should Be Equal As Integers    \${moder_low}    10
    Should Be Equal As Integers    \${afrl_low}     34
    Should Be Equal As Integers    \${psc}          83
    Should Be Equal As Integers    \${ccmr1_low}    257
    Should Be Equal As Integers    \${dier_low}     6
    Should Be Equal As Integers    \${ccer_low}     51
    Should Be Equal As Integers    \${cr1_low}      1
    Should Be Equal As Integers    \${tim5_nvic}    262144
    Should Be Equal As Integers    \${ch1_state}    2
    Should Be Equal As Integers    \${ch2_state}    2

    # A rising edge must not create a pulse with the falling-edge configuration.
    Execute Command    sysbus.gpioPortA OnGPIO 0 true    \${MACHINE}
    Run Capture Window
    \${left_before}=    Read Mailbox    0x20000020
    Should Be Equal As Integers    \${left_before}    0

    # PA0 falling edges traverse TIM5 CH1 -> IRQ 50 -> production TIM5_IRQHandler
    # -> the vendor HAL IRQ dispatcher -> the unchanged production encoder callback.
    Drive Falling Edge    0
    Drive Falling Edge    0
    \${left}=           Read Mailbox    0x20000020
    \${left_period}=    Read Mailbox    0x20000028
    Should Be Equal As Integers    \${left}    2
    Should Be True    \${left_period} > 0
    Should Be True    \${left_period} < 10000

    # Independent PA1 edges are serviced by CH2 on the same TIM5 NVIC line.
    Drive Falling Edge    1
    Drive Falling Edge    1
    Execute Command    emulation RunFor "0.001"    \${MACHINE}

    # The firmware performs production RobotWheelEncoder_DeInit after both
    # pulse streams have been observed. That path calls vendor HAL stop for CH1/CH2.
    \${complete}=       Read Mailbox    0x20000004
    Should Contain    \${complete}    E0020002
    \${right}=          Read Mailbox    0x20000024
    \${right_period}=   Read Mailbox    0x2000002C
    \${right_ts}=       Read Mailbox    0x20000034
    \${right_state}=    Read Mailbox    0x20000054
    \${active_channel}= Read Mailbox    0x20000058
    \${hal_state}=      Read Mailbox    0x2000005C
    \${capture_active}= Read Mailbox    0x20000060
    \${initialized}=    Read Mailbox    0x20000064
    Should Be Equal As Integers    \${right}    2
    Should Be True    \${right_period} > 0
    Should Be True    \${right_period} < 10000
    Should Be True    \${right_ts} > 0

    # Real HAL IRQ dispatch must clear CCxIF; real HAL stop must disable both
    # interrupt sources, capture enables and the timer.
    \${sr}=       Read Mailbox    0x2000003C
    \${dier}=     Read Mailbox    0x20000044
    \${ccer}=     Read Mailbox    0x20000048
    \${cr1}=      Read Mailbox    0x2000004C
    \${ch1_state}= Read Mailbox    0x20000038
    \${sr_low}=   Evaluate    \${sr} & 0x6
    \${dier_low}= Evaluate    \${dier} & 0x6
    \${ccer_low}= Evaluate    \${ccer} & 0x33
    \${cr1_low}=  Evaluate    \${cr1} & 0x1
    Should Be Equal As Integers    \${sr_low}            0
    Should Be Equal As Integers    \${dier_low}          0
    Should Be Equal As Integers    \${ccer_low}          34
    Should Be Equal As Integers    \${cr1_low}           0
    Should Be Equal As Integers    \${ch1_state}         1
    Should Be Equal As Integers    \${right_state}       1
    Should Be Equal As Integers    \${active_channel}    0
    Should Be Equal As Integers    \${hal_state}         1
    Should Be Equal As Integers    \${capture_active}    0
    Should Be Equal As Integers    \${initialized}       0
    \${faults}=    Read Mailbox    0x20000040
    Should Be Equal As Integers    \${faults}    0
