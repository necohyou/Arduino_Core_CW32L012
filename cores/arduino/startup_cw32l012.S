/*
  startup_cw32l012.S — GCC startup for CW32L012x8 (Cortex-M0+)
  Vector table follows the IRQn order of the SPL (cw32l012.h).
*/

  .syntax unified
  .cpu cortex-m0plus
  .fpu softvfp
  .thumb

.global g_pfnVectors
.global Default_Handler

/* linker symbols */
.word _sidata
.word _sdata
.word _edata
.word _sbss
.word _ebss

  .section .text.Reset_Handler
  .weak Reset_Handler
  .type Reset_Handler, %function
Reset_Handler:
  ldr   r0, =_estack
  mov   sp, r0

  /* copy .data from flash to RAM */
  ldr   r0, =_sdata
  ldr   r1, =_edata
  ldr   r2, =_sidata
  movs  r3, #0
  b     2f
1:
  ldr   r4, [r2, r3]
  str   r4, [r0, r3]
  adds  r3, r3, #4
2:
  adds  r4, r0, r3
  cmp   r4, r1
  bcc   1b

  /* zero .bss */
  ldr   r2, =_sbss
  ldr   r4, =_ebss
  movs  r3, #0
  b     4f
3:
  str   r3, [r2]
  adds  r2, r2, #4
4:
  cmp   r2, r4
  bcc   3b

  bl    SystemInit
  bl    __libc_init_array
  bl    main

  /* main() should never return */
5:
  b     5b
  .size Reset_Handler, . - Reset_Handler

  .section .text.Default_Handler,"ax",%progbits
Default_Handler:
Infinite_Loop:
  b     Infinite_Loop
  .size Default_Handler, . - Default_Handler

/* ------------------------------------------------------------------ */
  .section .isr_vector,"a",%progbits
  .type g_pfnVectors, %object
  .size g_pfnVectors, . - g_pfnVectors
g_pfnVectors:
  .word _estack                 /*  0: initial SP */
  .word Reset_Handler           /*  1: Reset */
  .word NMI_Handler             /*  2 */
  .word HardFault_Handler       /*  3 */
  .word 0                       /*  4: MemManage */
  .word 0                       /*  5: BusFault */
  .word 0                       /*  6: UsageFault */
  .word 0                       /*  7 */
  .word 0                       /*  8 */
  .word 0                       /*  9 */
  .word 0                       /* 10 */
  .word SVC_Handler             /* 11: SVCall */
  .word 0                       /* 12: DebugMon */
  .word 0                       /* 13 */
  .word PendSV_Handler          /* 14 */
  .word SysTick_Handler         /* 15 */

  /* external interrupts (IRQ0..IRQ31) */
  .word WDT_IRQHandler          /*  0 */
  .word LVD_IRQHandler          /*  1 */
  .word RTC_IRQHandler          /*  2 */
  .word FLASHRAM_IRQHandler     /*  3 */
  .word SYSCTRL_IRQHandler      /*  4 */
  .word GPIOA_IRQHandler        /*  5 */
  .word GPIOB_IRQHandler        /*  6 */
  .word GPIOC_IRQHandler        /*  7 */
  .word GPIOF_IRQHandler        /*  8 */
  .word DMACH12_IRQHandler      /*  9 */
  .word DMACH34_IRQHandler      /* 10 */
  .word CORDIC_IRQHandler       /* 11 */
  .word ADC1_IRQHandler         /* 12 */
  .word ATIM_IRQHandler         /* 13 */
  .word VC13_IRQHandler         /* 14 */
  .word VC24_IRQHandler         /* 15 */
  .word GTIM1_IRQHandler        /* 16 */
  .word GTIM2_IRQHandler        /* 17 */
  .word GTIM34_IRQHandler       /* 18 */
  .word LPTIM_IRQHandler        /* 19 */
  .word BTIM1_IRQHandler        /* 20 */
  .word BTIM2_IRQHandler        /* 21 */
  .word BTIM3_HALLTIM_IRQHandler/* 22 */
  .word I2C1_IRQHandler         /* 23 */
  .word I2C2_IRQHandler         /* 24 */
  .word SPI1_IRQHandler         /* 25 */
  .word SPI23_IRQHandler        /* 26 */
  .word UART1_IRQHandler        /* 27 */
  .word UART2_IRQHandler        /* 28 */
  .word UART3_IRQHandler        /* 29 */
  .word ADC2_DAC_IRQHandler     /* 30 */
  .word CLKFAULT_IRQHandler     /* 31 */

/* weak aliases -> Default_Handler (real handlers override them) */
.macro def_irq handler
  .weak \handler
  .thumb_set \handler, Default_Handler
.endm

  def_irq NMI_Handler
  def_irq HardFault_Handler
  def_irq SVC_Handler
  def_irq PendSV_Handler
  def_irq WDT_IRQHandler
  def_irq LVD_IRQHandler
  def_irq RTC_IRQHandler
  def_irq FLASHRAM_IRQHandler
  def_irq SYSCTRL_IRQHandler
  def_irq GPIOA_IRQHandler
  def_irq GPIOB_IRQHandler
  def_irq GPIOC_IRQHandler
  def_irq GPIOF_IRQHandler
  def_irq DMACH12_IRQHandler
  def_irq DMACH34_IRQHandler
  def_irq CORDIC_IRQHandler
  def_irq ADC1_IRQHandler
  def_irq ATIM_IRQHandler
  def_irq VC13_IRQHandler
  def_irq VC24_IRQHandler
  def_irq GTIM1_IRQHandler
  def_irq GTIM2_IRQHandler
  def_irq GTIM34_IRQHandler
  def_irq LPTIM_IRQHandler
  def_irq BTIM1_IRQHandler
  def_irq BTIM2_IRQHandler
  def_irq BTIM3_HALLTIM_IRQHandler
  def_irq I2C1_IRQHandler
  def_irq I2C2_IRQHandler
  def_irq SPI1_IRQHandler
  def_irq SPI23_IRQHandler
  def_irq UART1_IRQHandler
  def_irq UART2_IRQHandler
  def_irq UART3_IRQHandler
  def_irq ADC2_DAC_IRQHandler
  def_irq CLKFAULT_IRQHandler

/* SysTick_Handler is provided by the SPL (cw32l012_systick.c) */
