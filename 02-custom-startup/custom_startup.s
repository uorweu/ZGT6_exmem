  .syntax unified
  .cpu cortex-m4
  .fpu softvfp
  .thumb

.section .isr_vector, "a", %progbits /*allocatable section - contain data-address*/
.balign 4

.global g_pfnVectors /*vector table*/
g_pfnVectors:
  .word _estack /*first word supply the stack pointer*/
  .word Reset_Handler  /*resset_handler*/

// 16 core vector entries (include these first 2 words)

.word Default_Handler /* NMI */
.word Default_Handler /* HardFault */
.word Default_Handler /* MemManage */
.word Default_Handler /* BusFault */
.word Default_Handler /* UsageFault */
.word 0 /* Reserved */
.word 0 /* Reserved */
.word 0 /* Reserved */
.word 0 /* Reserved */
.word Default_Handler /* SVCall */
.word Default_Handler /* DebugMonitor */
.word 0 /* Reserved */
.word Default_Handler /* PenSV */
.word Default_Handler /* SysTick */


/* STM32F407 peripheral interrupts: IRQ 0 through IRQ 81 */
.rept 79 
  .word Default_Handler
.endr

.word 0 /* IRQ 79: reserved on STM32F407 */
.word Default_Handler /* IRQ 80: RNG */
.word Default_Handler /* IRQ 81: FPU */

.size g_pfnVectors, .-g_pfnVectors

.section .text.Reset_Handler, "ax", %progbits /*allocateable and execuatable - instructions*/
.global Reset_Handler
.type Reset_Handler, %function
.thumb_func


Reset_Handler:

    ldr r0, =_sidata
    ldr r1, =_sdata
    ldr r2, =_edata

CopyData:
    cmp r1, r2
    bhs DataReady

    ldr r3, [r0], #4
    str r3, [r1], #4
    b CopyData

DataReady:
    ldr r0, =_sbss
    ldr r1, =_ebss
    movs r2, #0

ClearBss:
    cmp r0, r1
    bhs BssReady

    str r2, [r0], #4
    b ClearBss


BssReady:
    bl main

MainReturned:
    b .

.size Reset_Handler, .-Reset_Handler

.section .text.Default_Handler, "ax", %progbits
.global Default_Handler 
.type Default_Handler, %function
.thumb_func

Default_Handler:
  b .

.size Default_Handler, .-Default_Handler



