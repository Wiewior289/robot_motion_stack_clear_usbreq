#include "robot_stm32_vacuum_platform_adapter.h"
#include "tim.h"
#include "stm32f4xx_it.h"
#include <stdint.h>
#include <stddef.h>
#define MB(o) (*(volatile uint32_t*)(0x20000000U+(o)))
#define RCC_AHB1ENR (*(volatile uint32_t*)0x40023830U)
#define RCC_APB1ENR (*(volatile uint32_t*)0x40023840U)
#define RCC_APB2ENR (*(volatile uint32_t*)0x40023844U)
#define NVIC_ISER1 (*(volatile uint32_t*)0xE000E104U)
TIM_HandleTypeDef htim1,htim2,htim3,htim5;
static RobotWheelEncoder encoder;
static RobotL298nDrive drive;
static RobotStm32VacuumPlatformAdapter adapter;
static uint32_t irq_count,last_service_tick;
void *memset(void*d,int v,size_t n){uint8_t*p=d;for(size_t i=0;i<n;i++)p[i]=(uint8_t)v;return d;}
void *memcpy(void*d,const void*s,size_t n){uint8_t*o=d;const uint8_t*i=s;for(size_t k=0;k<n;k++)o[k]=i[k];return d;}
void HAL_GPIO_WritePin(GPIO_TypeDef*g,uint16_t pin,GPIO_PinState state){if(state==GPIO_PIN_SET){g->BSRR=pin;g->ODR|=pin;}else{g->BSRR=((uint32_t)pin<<16);g->ODR&=~(uint32_t)pin;}}
HAL_StatusTypeDef HAL_TIM_IC_Start_IT(TIM_HandleTypeDef*h,uint32_t ch){if(!h||h->Instance!=TIM5)return HAL_ERROR;if(ch==TIM_CHANNEL_1){h->Instance->DIER|=1U<<1;h->Instance->CCER|=1U;return HAL_OK;}if(ch==TIM_CHANNEL_2){h->Instance->DIER|=1U<<2;h->Instance->CCER|=1U<<4;return HAL_OK;}return HAL_ERROR;}
HAL_StatusTypeDef HAL_TIM_IC_Stop_IT(TIM_HandleTypeDef*h,uint32_t ch){if(!h||h->Instance!=TIM5)return HAL_ERROR;if(ch==TIM_CHANNEL_1){h->Instance->DIER&=~(1U<<1);h->Instance->CCER&=~1U;return HAL_OK;}if(ch==TIM_CHANNEL_2){h->Instance->DIER&=~(1U<<2);h->Instance->CCER&=~(1U<<4);return HAL_OK;}return HAL_ERROR;}
HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef*h,uint32_t ch){if(!h||!h->Instance)return HAL_ERROR;if(ch==TIM_CHANNEL_1)h->Instance->CCER|=1U;else if(ch==TIM_CHANNEL_2)h->Instance->CCER|=1U<<4;else return HAL_ERROR;h->Instance->CR1|=1U;return HAL_OK;}
HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef*h,uint32_t ch){if(!h||!h->Instance)return HAL_ERROR;if(ch==TIM_CHANNEL_1)h->Instance->CCER&=~1U;else if(ch==TIM_CHANNEL_2)h->Instance->CCER&=~(1U<<4);else return HAL_ERROR;return HAL_OK;}
uint32_t HAL_TIM_GetActiveChannel(TIM_HandleTypeDef*h){return (uint32_t)h->Channel;}
uint32_t HAL_TIM_ReadCapturedValue(TIM_HandleTypeDef*h,uint32_t ch){if(ch==TIM_CHANNEL_1)return h->Instance->CCR1;if(ch==TIM_CHANNEL_2)return h->Instance->CCR2;return 0U;}
void HAL_TIM_IRQHandler(TIM_HandleTypeDef*h){uint32_t p=h->Instance->SR&h->Instance->DIER;if(p&(1U<<1)){h->Channel=HAL_TIM_ACTIVE_CHANNEL_1;(void)HAL_TIM_ReadCapturedValue(h,TIM_CHANNEL_1);HAL_TIM_IC_CaptureCallback(h);irq_count++;}if(p&(1U<<2)){h->Channel=HAL_TIM_ACTIVE_CHANNEL_2;(void)HAL_TIM_ReadCapturedValue(h,TIM_CHANNEL_2);HAL_TIM_IC_CaptureCallback(h);irq_count++;}h->Channel=HAL_TIM_ACTIVE_CHANNEL_CLEARED;}
void HAL_IncTick(void){} void HAL_I2C_EV_IRQHandler(I2C_HandleTypeDef*h){(void)h;} void HAL_I2C_ER_IRQHandler(I2C_HandleTypeDef*h){(void)h;} void HAL_PCD_IRQHandler(PCD_HandleTypeDef*h){(void)h;}
static void setup_timer(TIM_HandleTypeDef*h,TIM_TypeDef*t,uint32_t p,uint32_t a){h->Instance=t;t->CR1=0;t->PSC=p;t->ARR=a;t->EGR=1;t->SR=0;t->CNT=0;}
static void publish(void){RobotWheelEncoderSnapshot s;RobotStm32VacuumPlatformFeedback f;(void)RobotWheelEncoder_GetSnapshot(&encoder,&s);(void)RobotStm32VacuumPlatformAdapter_GetFeedback(&adapter,&f);MB(0x20)=s.pulse_count[0];MB(0x24)=s.pulse_count[1];MB(0x28)=s.pulse_period_us[0];MB(0x2C)=s.pulse_period_us[1];MB(0x30)=f.wheel[0].status;MB(0x34)=f.wheel[1].status;MB(0x38)=adapter.wheel_mode[0];MB(0x3C)=adapter.wheel_mode[1];MB(0x40)=adapter.startup_acquisition[0].status;MB(0x44)=adapter.startup_acquisition[1].status;MB(0x48)=(uint32_t)(int32_t)drive.left_command_permille;MB(0x4C)=(uint32_t)(int32_t)drive.right_command_permille;MB(0x50)=TIM1->CCR1;MB(0x54)=TIM3->CCR2;MB(0x58)=GPIOB->ODR&0xF000U;MB(0x5C)=adapter.handoff_complete;MB(0x60)=adapter.traction_fault_latched;MB(0x64)=irq_count;MB(0x68)=TIM2->CNT;MB(0x6C)=TIM1->CCER;MB(0x70)=TIM3->CCER;}
int main(void){
 static const RobotStm32VacuumPlatformAdapterConfig cfg={.wheel={{720U,191640U,100000U},{720U,191640U,100000U}},.differential_drive={235U,500,1000U,256U,0U,500,100000U},.stop={{720U,191640U,10U,50000U},{720U,191640U,10U,50000U}},.startup={{200U,50000U,50000U},{200U,50000U,50000U}}};
 MB(0x04)=0U;RCC_AHB1ENR|=3U;RCC_APB1ENR|=(1U<<0)|(1U<<1)|(1U<<3);RCC_APB2ENR|=1U<<0;NVIC_ISER1=1U<<18;
 GPIOA->MODER=(GPIOA->MODER&~0xFU)|0xAU;GPIOA->AFR[0]=(GPIOA->AFR[0]&~0xFFU)|0x22U;GPIOB->MODER=(GPIOB->MODER&~(0xFFU<<24))|(0x55U<<24);
 setup_timer(&htim1,TIM1,83U,999U);setup_timer(&htim2,TIM2,83U,0xFFFFFFFFU);setup_timer(&htim3,TIM3,83U,999U);setup_timer(&htim5,TIM5,83U,0xFFFFFFFFU);
 TIM5->CCMR1=0x0101U;TIM5->CCER=(1U<<1)|(1U<<5);TIM5->CR1=1U;TIM1->CCMR1=0x0068U;TIM3->CCMR1=0x6800U;TIM1->CR1=1U;TIM3->CR1=1U;
 if(!RobotWheelEncoder_Init(&encoder,&htim5)){MB(0x04)=0xE0030001U;for(;;)__asm volatile("wfi");}
 if(RobotL298nDrive_Init(&drive,&htim1,TIM_CHANNEL_1,&htim3,TIM_CHANNEL_2,0U,0U)!=ROBOT_L298N_OK){MB(0x04)=0xE0030002U;for(;;)__asm volatile("wfi");}
 if(!RobotStm32VacuumPlatformAdapter_Init(&adapter,&encoder,&cfg)){MB(0x04)=0xE0030003U;for(;;)__asm volatile("wfi");}
 if(!RobotStm32VacuumPlatformAdapter_AttachDrive(&adapter,&drive,50000U)){MB(0x04)=0xE0030004U;for(;;)__asm volatile("wfi");}
 if(!RobotStm32VacuumPlatformAdapter_StartDrive(&adapter)){MB(0x04)=0xE0030005U;for(;;)__asm volatile("wfi");}
 if(!RobotStm32VacuumPlatformAdapter_SetBodyVelocityTarget(&adapter,100,0)){MB(0x04)=0xE0030006U;for(;;)__asm volatile("wfi");}
 MB(0x04)=0xE0030000U;
 for(;;){uint32_t now=TIM2->CNT;if((uint32_t)(now-last_service_tick)>=1000U){last_service_tick=now;(void)RobotStm32VacuumPlatformAdapter_Service(&adapter);}publish();}
}
