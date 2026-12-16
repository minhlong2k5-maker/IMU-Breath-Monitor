"""Build + nạp + kiểm tra một mạch. Dùng qua:  .\\nap <imu|p16|ph> [--check|--build|--register] [--port COMx]
Màn hình chỉ in tóm tắt; log đầy đủ ở logs/.
"""
import argparse
import json
import re
import subprocess
import sys
import threading
import time
from pathlib import Path

import serial
from serial.tools import list_ports

ROOT = Path(__file__).resolve().parent.parent
LOGS = ROOT / "logs"
UIDS = ROOT / "tools/uids.json"
HEADERS = json.loads((ROOT / "tools/headers.json").read_text(encoding="utf-8"))
PIO = Path.home() / ".platformio/penv/Scripts/pio.exe"
OCD = ROOT / ".pio-core/packages/tool-openocd"

# (mẫu trong log OpenOCD, nguyên nhân, cách xử lý) - xét từ trên xuống
ERRORS = [
    (r"libusb_open\(\) failed", "Không mở được ST-Link: thiếu driver hoặc chương trình khác đang giữ",
     "Đóng STM32CubeProgrammer/CubeIDE; nếu vẫn lỗi thì cài driver ST-Link từ trang ST"),
    (r"Error: open failed|ST-LINK open failed", "Không thấy ST-Link",
     "Cắm lại ST-Link, đổi cáp/cổng USB; xem Device Manager có ST-Link không"),
    (r"[Tt]arget voltage (may be )?too low", "ST-Link không thấy điện áp mạch",
     "Cấp nguồn cho mạch, đo 3V3; ST-Link chính hãng cần nối chân 3V3 (VTref)"),
    (r"UNEXPECTED idcode", "IDCODE lạ: không phải STM32F103 chuẩn", "Chụp log gửi lại, đừng nạp tiếp"),
    (r"unable to connect to the target|Error connecting DP|cannot read IDR",
     "ST-Link tốt nhưng chip không trả lời", "Kiểm nguồn 3V3 và dây SWD theo bảng chân bên dưới"),
    (r"[Dd]evice [Pp]rotected|[Rr]ead[- ]?out protect|Device Security", "Chip đang khóa đọc/ghi Flash",
     "Mở khóa sẽ XÓA SẠCH chip - hỏi user trước"),
    (r"Verify Failed", "Nạp xong nhưng đọc lại không khớp", "Dây SWD dài/lỏng hoặc nguồn yếu: rút ngắn dây, nạp lại"),
    (r"Programming Failed|failed erasing|timed out while waiting for target", "Lỗi giữa lúc nạp",
     "Nguồn yếu hoặc dây lỏng: kiểm 3V3 khi nạp, nạp lại"),
]


def explain(log):
    for pattern, cause, fix in ERRORS:
        if re.search(pattern, log):
            return cause, fix
    return "Lỗi chưa có trong bảng", "Xem log, ghi lỗi mới vào docs/DEBUG_LOG.md"


def parse_chip(log):
    """Lấy IDCODE, dung lượng Flash, UID từ kết quả mdw. None nếu thiếu."""
    mem = {}
    for addr, words in re.findall(r"^0x([0-9a-f]{8}): ((?:[0-9a-f]{4,8} ?)+)", log, re.M):
        mem[int(addr, 16)] = words.split()
    try:
        uid = "-".join(mem[0x1FFFF7E8][:3])
        flash_kb = int(mem[0x1FFFF7E0][0], 16)
        idcode = int(mem[0xE0042000][0], 16)
    except (KeyError, IndexError):
        return None
    return {"uid": uid, "flash_kb": flash_kb, "idcode": idcode}


def check_uid(uids, board, uid):
    """'ok' | 'new' | tên mạch khác đang sở hữu UID này."""
    owner = uids.get(uid)
    return "new" if owner is None else "ok" if owner == board else owner


def pick_port(ports, wanted):
    """Trả (cổng, ghi chú). Cổng None = bỏ qua đọc UART."""
    if wanted:
        return wanted, ""
    usb = [p.device for p in ports if p.vid is not None]
    if len(usb) == 1:
        return usb[0], ""
    return None, "không có USB-UART" if not usb else "có nhiều cổng " + ", ".join(usb) + " -> thêm --port COMx"


def wiring(board):
    out = []
    for name in ("swd", "uart"):
        h = HEADERS[board][name]
        out.append(f"  {name.upper()} {h['ref']}: " + "  ".join(f"{i}={n}" for i, n in enumerate(h["pins"], 1)))
    return "\n".join(out)


def fail(msg, log=None):
    print(f"LỖI: {msg}" + (f"\n  log: {log}" if log else ""))
    sys.exit(1)


def openocd(name, commands, clone=False, under_reset=False):
    cmd = [str(OCD / "bin/openocd.exe"), "-s", str(OCD / "openocd/scripts"),
           "-f", "interface/stlink.cfg", "-c", "transport select swd"]
    if clone:
        cmd += ["-c", "set CPUTAPID 0x2ba01477"]
    cmd += ["-f", "target/stm32f1x.cfg"]
    if under_reset:
        cmd += ["-c", "reset_config srst_only srst_nogate connect_assert_srst"]
    return run(name, cmd + ["-c", commands], 60)


def run(name, cmd, timeout):
    try:
        r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=timeout)
        code, log = r.returncode, r.stdout + r.stderr
    except subprocess.TimeoutExpired as e:
        code, log = -1, f"{e.stdout or ''}{e.stderr or ''}\nQUÁ {timeout} s"
    LOGS.mkdir(exist_ok=True)
    (LOGS / f"{name}.log").write_text(log, encoding="utf-8")
    return code, log


def build(board):
    code, log = run(f"{board}_build", [str(PIO), "run", "-e", board], 900)
    if code:
        errs = [l for l in log.splitlines() if re.search(r"error|undefined reference", l, re.I)][:5]
        fail("build hỏng\n  " + "\n  ".join(errs), f"logs/{board}_build.log")
    print("1. Build OK  " + "  ".join(f"{k} {v}" for k, v in re.findall(r"(RAM|Flash):.*?([\d.]+%)", log)))


def probe(board):
    """Đọc chip. Tự thử lại: chip nhái (IDCODE khác) rồi giữ reset khi kết nối (firmware cũ ngủ/tắt SWD)."""
    # phải bọc echo [...]: OpenOCD không in kết quả lệnh nằm giữa chuỗi
    read = "init; echo [mdw 0xE0042000]; echo [mdh 0x1FFFF7E0]; echo [mdw 0x1FFFF7E8 3]; exit"
    mode = {}
    code, log = openocd(f"{board}_probe", read, **mode)
    if code and "0x2ba01477" in log:
        mode["clone"] = True
        code, log = openocd(f"{board}_probe", read, **mode)
    if code and re.search(r"unable to connect to the target|Error connecting DP|cannot read IDR", log):
        mode["under_reset"] = True
        code, log = openocd(f"{board}_probe", read.replace("init;", "init; reset halt;").replace("exit", "reset run; exit"), **mode)
    chip = parse_chip(log)
    if code or not chip:
        cause, fix = explain(log)
        fail(f"{cause}\n  -> {fix}\n{wiring(board)}", f"logs/{board}_probe.log")
    print(f"2. Chip OK   {chip['flash_kb']} KB  UID {chip['uid']}" + ("  (NGHI CHIP NHÁI)" if "clone" in mode else ""))
    if chip["idcode"] & 0xFFF != 0x410:
        fail(f"DEV_ID 0x{chip['idcode'] & 0xFFF:03x} không phải STM32F103 medium-density (0x410) - không nạp")
    return chip, mode


def verify_board(board, uid, register):
    uids = json.loads(UIDS.read_text(encoding="utf-8")) if UIDS.exists() else {}
    state = check_uid(uids, board, uid)
    if state == "new":
        if not register:
            fail(f"chip này chưa đăng ký. Nhìn tận mắt đúng là mạch '{board}' rồi chạy:  .\\nap {board} --register")
        uids[uid] = board
        UIDS.write_text(json.dumps(uids, indent=1), encoding="utf-8")
        print(f"   Đã ghi nhớ chip này là '{board}'")
    elif state != "ok":
        fail(f"ĐANG CẮM MẠCH '{state}', không phải '{board}' - đã chặn nạp")


def read_uart(port, board, secs):
    lines, end = [], time.time() + secs
    while time.time() < end and len(lines) < 5:
        line = port.readline().decode(errors="replace").strip()
        if line:
            lines.append(line)
    for line in lines:
        print("   | " + line[:120])
    if any(f"BOARD={board} " in line for line in lines):
        hsi = any("clk=HSI" in line for line in lines)
        print("4. UART OK" + ("  CẢNH BÁO: thạch anh 8 MHz không chạy (clk=HSI) - kiểm thạch anh + 2 tụ" if hsi else ""))
    else:
        print(f"4. UART: không thấy 'BOARD={board}'. LED có nháy không? Có -> kiểm TX/RX (nối chéo) và GND\n{wiring(board)}")


def type_through(port):
    """Chuyển những gì gõ trên bàn phím sang mạch (lệnh sweep, compare hỏi số; log, tune dừng khi bấm Enter)."""
    for line in sys.stdin:
        port.write(line.encode())


def talk(port, command, csv=None, idle=130):
    """Gửi 1 lệnh cho firmware, in trả lời tới dòng 'KET QUA'. True nếu không có [LOI].
    csv: ghi các dòng số liệu (bắt đầu bằng chữ số) và dòng tiêu đề vào file này thay vì in ra."""
    port.reset_input_buffer()
    port.write(f"\n{command}\n".encode())
    rows, last = [f"# {time.strftime('%Y-%m-%d %H:%M:%S')} {command}"], time.time()
    while time.time() - last < idle:
        line = port.readline().decode(errors="replace").strip()
        if line:
            last = time.time()
        if csv and re.match(r"ms,|\d+,", line):
            rows.append(line)
        elif line and not line.startswith("BOARD="):
            print("   | " + line[:160])
        if line.startswith("KET QUA:"):
            if csv:
                csv.write_text("\n".join(rows) + "\n", encoding="utf-8")
                print(f"   {max(len(rows) - 2, 0)} dòng số liệu -> {csv}")
            return line.endswith(" 0 LOI")
    print(f"   {idle} s không thấy gì từ mạch: chip treo hoặc đứt UART")
    return False


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser(prog="nap")
    ap.add_argument("board", choices=HEADERS)
    ap.add_argument("--build", action="store_true", help="chỉ build")
    ap.add_argument("--check", action="store_true", help="chỉ đọc chip, không nạp")
    ap.add_argument("--register", action="store_true", help="ghi nhớ chip đang cắm là mạch này rồi nạp")
    ap.add_argument("--test", action="store_true", help="nạp xong chạy luôn lệnh 'all'")
    ap.add_argument("--cmd", help="không nạp, chỉ gửi 1 lệnh cho mạch đang chạy, vd --cmd \"motor 20\"")
    ap.add_argument("--csv", metavar="TEN", help="đi cùng --cmd \"log ...\": ghi số liệu vào logs/TEN.csv")
    ap.add_argument("--port", help="cổng USB-UART, vd COM5")
    ap.add_argument("--secs", type=float, default=4, help="số giây đọc UART")
    a = ap.parse_args()

    if a.cmd:
        name, note = pick_port(list_ports.comports(), a.port)
        if not name:
            fail(note)
        try:
            with serial.Serial(name, 115200, timeout=0.5) as uart:
                if sys.stdin.isatty():
                    threading.Thread(target=type_through, args=(uart,), daemon=True).start()
                sys.exit(0 if talk(uart, a.cmd, LOGS / f"{a.csv}.csv" if a.csv else None) else 1)
        except serial.SerialException:
            fail(f"không mở được {name} (chương trình khác đang giữ?)")

    if not a.check:
        build(a.board)
    if a.build:
        return
    chip, mode = probe(a.board)
    if a.check:
        return
    verify_board(a.board, chip["uid"], a.register)

    name, note = pick_port(list_ports.comports(), a.port)
    uart = None
    if name:
        try:
            uart = serial.Serial(name, 115200, timeout=0.5)
        except serial.SerialException:
            note = f"không mở được {name} (chương trình khác đang giữ?)"
    elf = (ROOT / f".pio/build/{a.board}/firmware.elf").as_posix()
    code, log = openocd(f"{a.board}_flash", f"program {{{elf}}} verify reset exit", **mode)
    if code or "** Verified OK **" not in log:
        cause, fix = explain(log)
        fail(f"{cause}\n  -> {fix}", f"logs/{a.board}_flash.log")
    print("3. Nạp + verify OK, đã reset")
    if uart:
        read_uart(uart, a.board, a.secs)
        ok = talk(uart, "all") if a.test else True
        uart.close()
        sys.exit(0 if ok else 1)
    print(f"4. Bỏ qua UART: {note}")
    if a.test:
        fail("--test cần USB-UART")


if __name__ == "__main__":
    main()
