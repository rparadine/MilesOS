/*
 * File: backtrace.h
 * Description: Lists the function calls that led to a problem.
 *
 * Future features:
 *   - Show the names of the functions
 *   - List the calls of a program or another thread
 */

#ifndef MILESOS_BACKTRACE_H
#define MILESOS_BACKTRACE_H

#include <stdint.h>

/*
 * Print where each call came from, latest first, as part of an error report.
 * Takes the RBP register of the function to start from. It may be wrong, because
 * the problem could have damaged it or the stack.
 */
void backtrace_print(uint64_t frame_pointer);

#endif
