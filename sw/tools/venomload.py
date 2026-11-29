"""Venom32 yukleyici: bir .bin programini UART'tan Venom32'ye gonderir, sonra terminal olur.

Kurulum (bir kez):   pip install pyserial
Kullanim:            python venomload.py COM4 build/echo.bin
Sadece terminal:     python venomload.py COM4
Cikis:               Ctrl+C

Not: PuTTY aciksa kapat, ayni COM portunu iki program ayni anda kullanamaz.
"""
import sys, time, threading

try:
    import serial
except ImportError:
    sys.exit("pyserial yok. Once su komutu calistir:  pip install pyserial")

BAUD = 115200


def upload(port, data):
    print(f"{len(data)} bayt gonderiliyor...")
    port.reset_input_buffer()
    port.write(b"V" + len(data).to_bytes(4, "little"))
    for i in range(0, len(data), 256):
        port.write(data[i:i + 256])
    port.flush()

    deadline = time.time() + 5
    while time.time() < deadline:
        b = port.read(1)
        if b == b"K":
            got = int.from_bytes(port.read(4), "little")
            want = sum(data) & 0xFFFFFFFF
            if got == want:
                print("Yukleme tamam, program calisiyor.\n")
                return True
            print(f"HATA: toplam tutmadi (gelen {got}, beklenen {want})")
            return False
        if b == b"E":
            print("HATA: program cok buyuk (en fazla 56 KB)")
            return False
    print("HATA: Venom cevap vermedi. Kartta reset dugmesine basip tekrar dene.")
    return False


def terminal(port):
    stop = False

    def reader():
        while not stop:
            d = port.read(port.in_waiting or 1)
            if d:
                sys.stdout.write(d.decode("latin-1"))
                sys.stdout.flush()

    threading.Thread(target=reader, daemon=True).start()
    try:
        if sys.platform == "win32":
            import msvcrt
            while True:
                c = msvcrt.getwch()
                port.write(c.encode("latin-1", "replace"))
        else:
            import tty, termios
            fd = sys.stdin.fileno()
            old = termios.tcgetattr(fd)
            try:
                tty.setraw(fd)
                while True:
                    c = sys.stdin.read(1)
                    if c == "\x03":
                        break
                    port.write(c.encode("latin-1", "replace"))
            finally:
                termios.tcsetattr(fd, termios.TCSADRAIN, old)
    except KeyboardInterrupt:
        pass
    stop = True
    print("\nCikis.")


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    port = serial.Serial(sys.argv[1], BAUD, timeout=0.1)
    if len(sys.argv) > 2:
        data = open(sys.argv[2], "rb").read()
        if not upload(port, data):
            return
    else:
        print("Terminal modu (Ctrl+C ile cik).")
    terminal(port)


if __name__ == "__main__":
    main()
