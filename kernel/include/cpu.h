/*
 * File: cpu.h
 * Description: Declares the small CPU operations that C code cannot do on its own.
 *
 * Future features:
 *   - Detect which features the CPU supports
 *   - Turn on CPU protections against running or reading the wrong memory
 *   - Sleep until the next interrupt when there is nothing to do
 *   - Save and restore floating point registers for user programs
 */

#ifndef MILESOS_CPU_H
#define MILESOS_CPU_H

// Stop hardware from interrupting this CPU.
void cpu_disable_interrupts(void);

// Turn interrupts off and stops the CPU permanently.
_Noreturn void cpu_halt_forever(void);

#endif
