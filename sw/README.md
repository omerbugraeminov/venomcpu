# Venom32 yazilim klasoru (sw/)

C programlarini Venom32'de calistirmak icin gereken her sey.

## Nasil calisir
1. Kart bir kez **bootloader** ile yuklenir (`src/program0..3.hex` = bootloader).
2. C programi derlenir -> `build/<isim>.bin`.
3. `tools/venomload.py` programi UART'tan gonderir, Venom 0x1000'e yazar ve calistirir.
4. Program bitince (`main` donunce) bootloader'a geri doner. Yeni program gonderebilirsin.

## Bellek haritasi
| Adres | Ne |
|---|---|
| 0x0000 - 0x0FFF | bootloader |
| 0x1000 - 0xEFFF | kullanici programi (en fazla 56 KB) |
| ... 0xFF00 | yigin (asagi buyur) |
| 0xFFF0 | UART: yaz = gonder, oku = bit0 TX mesgul, bit1 RX bayt var |
| 0xFFF4 | UART: oku = gelen bayt |

## Derleme
Bir kez LLVM kur (Windows):  `winget install LLVM.LLVM`  (sonra terminali kapatip ac)
```
python sw/build.py sw/examples/echo.c     # -> sw/build/echo.bin
python sw/build.py boot                   # -> sw/build/boot_hex/program0..3.hex (src/'ye kopyalanir)
```
Linux'ta `./build.sh` de ayni isi yapar.
Derleyici: clang (RISC-V hedefi), `-march=rv32ima_zicsr_zifencei_zba_zbb_zbs`.

## Yukleme (Windows)
```
pip install pyserial
python tools/venomload.py COM4 build/echo.bin
```
PuTTY acik olmamali. Kartta reset dugmesi bootloader'i yeniden baslatir.
PuTTY'den `R` tusuna basmak, bellekteki son programi tekrar calistirir.

## Kutuphane (lib/venom.h)
`putc`, `getc`, `kbhit`, `puts`, `printf` (%d %u %x %c %s), `memset`, `memcpy`.
Not: RX'te tek baytlik yer var; cok hizli gelen baytlar (yapistirma) kaybolabilir.
