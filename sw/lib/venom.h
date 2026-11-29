// Venom32 kucuk kutuphanesi
#ifndef VENOM_H
#define VENOM_H

#define UART_STATUS (*(volatile unsigned int *)0xFFF0)  // bit0 = TX mesgul, bit1 = RX bayt var
#define UART_TX     (*(volatile unsigned char *)0xFFF0)
#define UART_RX     (*(volatile unsigned int *)0xFFF4)

void putc(char c);
char getc(void);
int  kbhit(void);              // bayt geldi mi? (beklemeden)
void puts(const char *s);
void printf(const char *fmt, ...);

void *memset(void *d, int c, unsigned int n);
void *memcpy(void *d, const void *s, unsigned int n);

#endif
