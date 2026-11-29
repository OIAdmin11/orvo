// console.h -- serial console (see console.c).
#pragma once
void console_start(void);          // route ":" lines from the UART console to the command handler
void console_print_help(void);
