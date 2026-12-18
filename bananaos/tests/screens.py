"""Check stable areas of SDL's 32-bit captures, ignoring clocks and seek bars."""
import struct
from pathlib import Path


def check(name, regions):
    bmp = Path(f"build/{name}.bmp").read_bytes()
    offset = struct.unpack_from("<I", bmp, 10)[0]
    geometry = struct.unpack_from("<iiHH", bmp, 18)
    if (bmp[:2] != b"BM" or geometry != (1024, 768, 1, 32)
            or len(bmp) != offset + 1024 * 768 * 4):
        raise ValueError(f"{name}: invalid capture")
    for (left, top, right, bottom), rgb, minimum in regions:
        color = bytes.fromhex(rgb)[::-1]
        count = 0
        for y in range(top, bottom):
            row = offset + 4096 * (767 - y)
            count += sum(bmp[i:i+3] == color for i in range(row+left*4, row+right*4, 4))
        if count < minimum:
            raise ValueError(f"{name}: {count} pixels of #{rgb}, expected >= {minimum}")


check("top", [((100, 130, 920, 600), "113a57", 120000),
              ((200, 672, 824, 768), "ffffff", 400)])  # subtitle
check("remote", [((420,210,605,405), "63b6ff", 2600),((430, 223, 594, 392), "ffffff", 16500),
                 ((32, 600, 990, 702), "2c2c2e", 65000)])
check("settings", [((34, 106, 504, 172), "102944", 20000),
                   ((886, 200, 961, 265), "2c2c2e", 2900)])
check("browser", [((35, 105, 990, 181), "102944", 48000),
                  ((100, 190, 939, 260), "ffffff", 340)])
check("queue", [((440, 90, 584, 228), "ffffff", 9000),
                ((132, 325, 900, 380), "102944", 25000)])
check("music", [((44, 100, 584, 640), "f5af38", 95000),
                ((628, 150, 988, 220), "ffffff", 250)])
check("flow", [((312, 44, 712, 444), "148776", 55000),
               ((312, 44, 712, 444), "feba6a", 6000)])
check("brand", [((390,162,510,387),"0a84ff",5700), ((512,140,643,390),"ffffff",8000), ((420,425,605,490),"ffffff",2600),
                ((325,693,699,737),"63b6ff",450)])
check("home", [((36,104,988,218),"102944",76000),
               ((36,450,988,584),"1c1c1e",85000)])
check("subs", [((34,104,990,340),"102944",46000)])
check("songs", [((34,194,990,281),"102944",52000)])
check("background", [((50, 658, 974, 696), "63b6ff", 250)])
for name in ("return", "background"):
    bmp = Path(f"build/{name}.bmp").read_bytes()
    offset = struct.unpack_from("<I", bmp, 10)[0]
    if any(bmp[offset:offset + 4096 * 68:4]):
        raise ValueError(f"{name}: expected an empty footer below the controls or track")
print("PASS: thirteen fresh captures including the startup-only repository URL")
