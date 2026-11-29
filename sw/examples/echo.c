#include "venom.h"

int main(void) {
    printf("\nVenom32'den merhaba! C programi calisiyor.\n");
    printf("Bir seyler yaz, buyuk harfe cevirip geri yollarim. (q = cikis)\n> ");
    int sayac = 0;
    while (1) {
        char c = getc();
        if (c == 'q') break;
        if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
        if (c == '\b' || c == 127) {      // silme tusu: geri git, bosluk yaz, geri git
            printf("\b \b");
            continue;
        }
        if (c == '\r') {
            sayac++;
            printf("\n[%d. satir] > ", sayac);
            continue;
        }
        putc(c);
    }
    printf("\nGule gule! Bootloader'a donuyorum.\n");
    return 0;
}
