"""Full 16 MB backup of the board, before you flash it. The result can hold old Wi-Fi
passwords, so keep it out of git (*.bin is ignored).

  uvx --from esptool python tools/backup.py /dev/cu.usbserial-XXXX <folder>

 The chip hashes each 64 KB block; blank blocks are not sent.
Every block, blank or read, must match the chip's own MD5. Safe to run again:
finished blocks are kept in <folder>/blocks/."""
import hashlib, pathlib, sys, time
import esptool

PORT, BLOCK, SIZE = sys.argv[1], 0x10000, 0x1000000
BASE = pathlib.Path(sys.argv[2])
DIR = BASE / "blocks"
DIR.mkdir(parents=True, exist_ok=True)
BLANK = b"\xff" * BLOCK
md5 = lambda b: hashlib.md5(b).hexdigest()


def connect(baud):
    esp = esptool.detect_chip(PORT, 115200).run_stub()
    esptool.attach_flash(esp)
    esp.flash_set_parameters(SIZE)
    if baud != 115200:
        esp.change_baud(baud)
    return esp


t0 = time.time()
esp = connect(230400)
want = [esp.flash_md5sum(a, BLOCK) for a in range(0, SIZE, BLOCK)]
todo = [i for i, h in enumerate(want) if h != md5(BLANK)]
print(f"{len(todo)} of {len(want)} blocks hold data, hashed in {time.time()-t0:.0f}s", flush=True)

for n, i in enumerate(todo):
    f = DIR / f"{i:03d}.bin"
    if f.exists() and md5(f.read_bytes()) == want[i]:
        continue
    for attempt in range(5):
        try:
            data = esp.read_flash(i * BLOCK, BLOCK)
            if md5(data) == want[i]:
                f.write_bytes(data)
                break
            print(f"block {i}: hash mismatch", flush=True)
        except Exception as e:
            print(f"block {i}: {e}", flush=True)
            esp._port.close()
            time.sleep(1)
            esp = connect(230400 if attempt < 2 else 115200)
    else:
        sys.exit(f"BACKUP FAILED at block {i}")
    if n % 16 == 0:
        print(f"{n+1}/{len(todo)} at {time.time()-t0:.0f}s", flush=True)

image = b"".join((DIR / f"{i:03d}.bin").read_bytes() if i in set(todo) else BLANK for i in range(len(want)))
assert len(image) == SIZE
assert all(md5(image[i * BLOCK:(i + 1) * BLOCK]) == h for i, h in enumerate(want))
out = BASE / "original-16mb.bin"
out.write_bytes(image)
esp.hard_reset()
print(f"BACKUP VERIFIED {hashlib.sha256(image).hexdigest()} in {time.time()-t0:.0f}s")
