#!/usr/bin/env python3
"""可选的 Windows ConPTY 界面回归测试。只使用 Python 标准库，不接触玩家目录。"""

import ctypes as ct
import os
import re
import subprocess
import tempfile
import threading
import time
import unicodedata
from contextlib import ExitStack, contextmanager
from ctypes import wintypes as win
from pathlib import Path
from unittest.mock import patch

from integration_test import EXE

if os.name != "nt":
    raise SystemExit("该测试需要支持 ConPTY 的 Windows。")

import msvcrt

kernel = ct.WinDLL("kernel32", use_last_error=True)
HANDLE, DWORD, PTR, SIZE = win.HANDLE, win.DWORD, ct.c_void_p, ct.c_size_t


class Coord(ct.Structure):
    _fields_ = [("x", ct.c_short), ("y", ct.c_short)]


class StartupInfoEx(ct.Structure):
    _fields_ = [
        ("cb", DWORD), ("lpReserved", PTR), ("lpDesktop", PTR), ("lpTitle", PTR),
        ("dwX", DWORD), ("dwY", DWORD), ("dwXSize", DWORD), ("dwYSize", DWORD),
        ("dwXCountChars", DWORD), ("dwYCountChars", DWORD), ("dwFillAttribute", DWORD),
        ("dwFlags", DWORD), ("wShowWindow", win.WORD), ("cbReserved2", win.WORD),
        ("lpReserved2", PTR), ("hStdInput", HANDLE), ("hStdOutput", HANDLE),
        ("hStdError", HANDLE), ("lpAttributeList", PTR),
    ]


class ProcessInfo(ct.Structure):
    _fields_ = [("process", HANDLE), ("thread", HANDLE), ("pid", DWORD), ("tid", DWORD)]


def api(name, result, *args):
    func = getattr(kernel, name)
    func.argtypes, func.restype = args, result
    return func


def check(ok):
    if not ok:
        raise ct.WinError(ct.get_last_error())


def start_game(stack, console, directory, motion, intro=False):
    init = api("InitializeProcThreadAttributeList", win.BOOL, PTR, DWORD, DWORD, PTR)
    update = api("UpdateProcThreadAttribute", win.BOOL, PTR, DWORD, SIZE, PTR, SIZE, PTR, PTR)
    create = api("CreateProcessW", win.BOOL, win.LPCWSTR, win.LPWSTR, PTR, PTR, win.BOOL,
                 DWORD, PTR, win.LPCWSTR, PTR, PTR)
    size = SIZE()
    init(None, 1, 0, ct.byref(size))
    attrs = ct.create_string_buffer(size.value)
    check(init(attrs, 1, 0, ct.byref(size)))
    stack.callback(api("DeleteProcThreadAttributeList", None, PTR), attrs)
    # PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE
    check(update(attrs, 0, 0x20016, console, ct.sizeof(HANDLE), None, None))
    startup, info = StartupInfoEx(), ProcessInfo()
    startup.cb = ct.sizeof(startup)
    startup.lpAttributeList = ct.addressof(attrs)
    startup.dwFlags = subprocess.STARTF_USESTDHANDLES  # 不继承测试进程的重定向流
    args = [str(EXE), "--mute", "--no-intro", "--seed", "29450"]
    if intro:
        args.remove("--no-intro")
    if not motion:
        args.append("--reduce-motion")
    command = ct.create_unicode_buffer(subprocess.list2cmdline(args))
    with patch.dict(os.environ, HEXGUESS_DATA_DIR=str(directory)):
        check(create(str(EXE), command, None, None, False, 0x80000, None, str(directory),
                     ct.byref(startup), ct.byref(info)))
    close = api("CloseHandle", win.BOOL, HANDLE)
    stack.callback(close, info.process)
    close(info.thread)
    return info.process


@contextmanager
def game(directory, width, height, motion=False, players=False, intro=False):
    """把输入输出连接到独立控制台，所有句柄均在断言失败后释放。"""
    with ExitStack() as stack:
        reader, writer = os.pipe()
        output, stream = os.pipe()
        stack.callback(os.close, output)
        stack.callback(os.close, writer)
        console = HANDLE()
        create = api("CreatePseudoConsole", ct.c_long, Coord, HANDLE, HANDLE, DWORD, PTR)
        try:
            result = create(Coord(width, height), msvcrt.get_osfhandle(reader),
                            msvcrt.get_osfhandle(stream), 0, ct.byref(console))
            assert result == 0, f"CreatePseudoConsole failed: {result:#x}"
        finally:
            os.close(reader)
            os.close(stream)
        screen = Terminal(console, writer, width, height)

        def drain():
            while True:
                data = os.read(output, 65536)
                if not data:
                    break
                screen.chunks.append(data)

        thread = threading.Thread(target=drain, daemon=True)
        thread.start()
        stack.callback(thread.join, 2)
        stack.callback(api("ClosePseudoConsole", None, HANDLE), console)
        process = start_game(stack, console, directory, motion, intro)
        wait = api("WaitForSingleObject", DWORD, HANDLE, DWORD)
        try:
            if intro:
                screen.expect("ARCADE SYSTEM", "载入加密字符")
            elif players:
                screen.expect("切换玩家", "访客")
            else:
                screen.expect("榜单与回放", "密码破译")
            yield screen
            screen.send("0")
            assert wait(process, 4000) == 0, "未能正常返回大厅退出"
            code = DWORD()
            check(api("GetExitCodeProcess", win.BOOL, HANDLE, PTR)(process, ct.byref(code)))
            assert code.value == 0, code.value
        finally:
            if wait(process, 0) == 258:
                api("TerminateProcess", win.BOOL, HANDLE, win.UINT)(process, 1)
                wait(process, 1000)


class Terminal:
    def __init__(self, console, writer, width, height):
        self.console, self.writer = console, writer
        self.width, self.height = width, height
        self.chunks = []

    def resize(self, width, height):
        resize = api("ResizePseudoConsole", ct.c_long, HANDLE, Coord)
        result = resize(self.console, Coord(width, height))
        assert result == 0, f"ResizePseudoConsole failed: {result:#x}"
        self.width, self.height = width, height

    def send(self, keys):
        data = keys.encode("utf-8")
        written = os.write(self.writer, data)
        assert written == len(data)

    def click(self, x, y):
        self.send(f"\x1b[<0;{x};{y}M\x1b[<0;{x};{y}m")

    def text(self):
        # 只重建画面中的文字。按终端列数处理中文，忽略颜色和光标样式。
        data = b"".join(self.chunks).decode("utf-8", errors="replace")
        data = re.sub(r"\x1b\][^\x07]*\x07", "", data)
        data = data.rsplit("\x1b[2J", 1)[-1]
        cells = [[" "] * self.width for _ in range(self.height)]
        x = y = 0
        for params, cmd, char in re.findall(r"\x1b\[([?0-9;]*)([A-Za-z])|([^\x1b])", data):
            if char == "\r":
                x = 0
            elif char == "\n":
                y += 1
            elif char == "\b":
                x = max(0, x - 1)
            elif char:
                size = 2 if unicodedata.east_asian_width(char) in "WF" else 1
                if 0 <= x <= self.width - size and 0 <= y < self.height:
                    cells[y][x:x + size] = [char] + [""] * (size - 1)
                x += size
            elif cmd not in "mhl" and not params.startswith("?"):
                values = [int(n or 0) for n in params.split(";")]
                n = values[0] or 1
                if cmd in ("H", "f"):
                    x = (values[1] or 1) - 1 if len(values) > 1 else 0
                    y = n - 1
                elif cmd == "G":
                    x = n - 1
                elif cmd in "ABCD":
                    x += {"C": n, "D": -n}.get(cmd, 0)
                    y += {"A": -n, "B": n}.get(cmd, 0)
                elif cmd in "KX" and 0 <= y < self.height:
                    end = min(x + n, self.width) if cmd == "X" else self.width
                    for col in range(max(x, 0), end):
                        cells[y][col] = " "
        return "\n".join("".join(row) for row in cells)

    def expect(self, *words, absent=()):
        deadline = time.monotonic() + 5
        while True:
            text = self.text()
            if all(s in text for s in words) and not any(s in text for s in absent):
                return
            if time.monotonic() >= deadline:
                raise AssertionError(f"需要 {words}，不应出现 {absent}\n{text}")
            time.sleep(0.04)

    def go(self, keys, *words, absent=()):
        self.send(keys)
        self.expect(*words, absent=absent)


def test_replay_controls(directory):
    path = directory / "replays.txt"
    rows = [f"R1|2026-12-23 10:{i:02d}|0|1|0|玩家{i:02d}|1F2|3|3|1:H|2:125|3:1F2\n"
            for i in range(20, 0, -1)]
    original = "".join(rows).encode("utf-8")
    path.write_bytes(original)
    with game(directory, 40, 16) as t:
        t.go("r", "01–03/20", "玩家20")
        t.click(37, 14)
        t.expect("02–04/20")
        t.go("\x1b[<65;12;10M", "03–05/20")
        t.go("\x1b[<64;12;10M", "02–04/20")
        t.click(10, 10)
        t.expect("玩家17", "第 1/3 步", "已知 1__", absent=("1F2",))
        t.click(24, 14)
        t.expect("第 2/3 步", "+o-", absent=("1F2",))
        t.go(" ", "暂停")
        t.go(" ", "第 2/3 步", "播放", absent=("1F2",))
        t.go(" ", "暂停")
        t.expect("第 3/3 步", "答案 1F2", "重播")
        t.go(" ", "第 1/3 步", "暂停", absent=("1F2",))
        t.go("\x1b[F", "第 3/3 步", "重播")
        t.go("\x1b[D", "第 2/3 步", absent=("1F2",))
        t.go("\x1b[C", "第 3/3 步")
        t.go("\r", "02–04/20", ">04  玩家17")
        t.go("\x1b[F", "18–20/20", ">20  玩家01")
        t.resize(88, 27)
        t.expect(">20  2026", "玩家01", "F8 音乐")
        t.resize(40, 16)
        t.expect("18–20/20", ">20  玩家01")
        t.go("\r", "第 1/3 步", "玩家01")
        t.go("\x1b", "18–20/20")
        t.go("\x1b", "榜单与回放")
    assert path.read_bytes() == original
    print("PASS 40×16 回放、鼠标滚动、自动播放、前后单步与窗口缩放")


def test_matches(directory, width, height, motion):
    path = directory / "replays.txt"
    with game(directory, width, height, motion) as t:
        t.go("21Player\r", "机会 8/8")
        t.go("/HINT\r125\r125\r1F2\r", "破译成功", "102  分")
        t.go("r", "对局回放", "Player")
        t.go("\r", "第 1/4 步", "提示", absent=("1F2",))
        t.go("\x1b[C\x1b[C", "第 3/4 步", "重复", absent=("1F2",))
        for title in ("对局回放", "破译成功", "榜单与回放"):
            t.go("\x1b", title)
        t.go("5", "单局 · 简单", "Player", "102")
        t.go("\x1b[C", "单局 · 困难", "本组暂无")
        t.go("\x1b", "榜单与回放")
        t.go("41", "直接回车使用 Player")
        t.go("\rBob\r", "选择赛制", "三局两胜")
        t.go("2", "第1局", "P1")
        t.go("F80\r", "玩家 2 已准备", absent=("F80",))
        assert "F80" not in path.read_text(encoding="utf-8")
        t.go("\r", "第1局", "P2")
        t.go("125\r10A\r", "1 : 0", "下一局 P2")
        t.go("\r", "第2局", "P2", "1:0")
        t.go("125\r7F9\r", "玩家 1 已准备", absent=("7F9", "125"))
        t.go("\r", "第2局", "P1", "1:0")
        t.go("8A5\r", "2 : 0", "系列赛冠军", "Player")
        assert len(path.read_text(encoding="utf-8").splitlines()) == 5
        assert "games=3" in (directory / "profile.txt").read_text(encoding="utf-8")
        t.go("\x1b", "榜单与回放")
        t.go("31\r", "机会 8/8")
        for secret in ("091", "761"):
            t.go(secret + "\r", "下一关")
            t.go("\r", "机会 8/8", absent=("下一关",))
        t.go("C41\r", "完成试炼")
        t.go("\x1b", "榜单与回放")
        assert "闯关三关·简单" in (directory / "leaderboard.txt").read_text(encoding="utf-8")
        before = {p: p.read_bytes() for p in directory.glob("*.txt")}
        t.go("41\rBob\r", "选择赛制")
        t.go("1", "机会 8/8")
        t.go("/HINT\r" * 2 + "125\r" * 6, "玩家 2 已准备", absent=("125",))
        t.go("\x1b", "取消本场对战", absent=("125",))
        t.go("\x1b[C\r", "榜单与回放")
        assert before == {p: p.read_bytes() for p in directory.glob("*.txt")}
        t.go("\x1b[21~", "声音与动效", "音量 70%")  # F10
        t.go("-", "音量 60%")
        t.go("\x1b", "榜单与回放")
    with game(directory, width, height, motion) as t:
        t.go("\x1b[21~", "声音与动效", "音量 60%")
        t.go("\x1b", "榜单与回放")
    assert not list(directory.glob("*.tmp"))
    print(f"PASS {width}×{height} 单局、分类榜、双人换手、系列赛冠军与闯关结算")


def test_challenges(directory):
    with game(directory, 40, 16) as t:
        t.click(20, 15)
        t.expect("新手教学", "输入 3BF")
        t.go("3BF\r", "第 2/3 步", "错位")
        t.resize(88, 27)
        t.expect("猜测历史", "3BF")
        t.go("\x1bOS", "输入 A3F", "机会 6/8")  # F4
        t.go("a3f\r", "教学完成", "不计战绩")
        t.go("\x1b", "榜单与回放")
        assert not list(directory.glob("*.txt"))
        t.resize(40, 16)
        t.go("d", "每日挑战", "开始挑战")
        t.go("\rAna\r/HINT\r", "机会 7/8")
        t.go("\x1b", "离开每日挑战")
        t.go("\x1b[C\r", "榜单与回放")
        answer = (directory / "save-daily.txt").read_text(encoding="utf-8").splitlines()[1].split("|")[6]
        t.go("d", "继续今日挑战")
        t.go("\r", "机会 7/8", "已恢复存档")
        t.go(answer + "\r", "首次成绩", "连续完成 1 天")
        t.go("\x1b", "榜单与回放")
        t.go("d", "今日首次成绩", "练习一局")
        t.go("\x1b", "榜单与回放")
        t.go("t\r", "机会 8/8", "限时连胜")
        t.go("1F2\rF80\r", "320分", "2连胜")
        t.go("/END\r", "限时结算", "总分 320", "连胜奖励 10")
        t.go("\x1b", "榜单与回放")
        assert len((directory / "replays.txt").read_text(encoding="utf-8").splitlines()) == 3
    print("PASS 鼠标教学、切换宽度、每日续玩与限时连胜")


def test_profiles(directory):
    settings = "\x1b[21~"
    with game(directory, 40, 16) as t:
        t.go("p2Ana\r", "榜单与回放", "Ana")
        t.go(settings + "tf", "青绿", "闪烁 关")
        t.go("\x1b", "榜单与回放")
        t.go("21\r125\r1F\x1b[17~", "进度已保存")  # F6
        path = directory / "player2-save-solo.txt"
        before = path.read_bytes()
        t.go("21\r/SAVE\r", "覆盖原来的存档")
        t.go("\x1b", "机会 8/8")
        assert path.read_bytes() == before
        t.go("\x1b", "保存退出")
        t.go("\x1b[C\r", "榜单与回放")
        t.go("pg", "访客模式")
        t.go(settings, "蓝紫", "闪烁 开")
        t.go("tt", "黑白")
        t.go("\x1b", "榜单与回放")
        assert path.read_bytes() == before
    with game(directory, 40, 16, players=True) as t:
        t.go("2", "榜单与回放", "Ana")
        t.go(settings, "青绿", "闪烁 关")
        t.go("\x1b", "榜单与回放")
        t.go("c", "存档续玩", "机会 7/8")
        t.go("2", "已恢复存档", "机会 7/8")
        assert not path.exists()
        t.go("2\r", "破译成功", "140  分")
        t.go("\x1b", "榜单与回放")
    assert not (directory / "profile.txt").exists()
    assert not (directory / "tui-settings.txt").exists()
    print("PASS 档案选择、主题隔离、存档覆盖取消及跨进程恢复输入框")


def test_companion_and_fireworks(directory):
    with game(directory, 96, 33, motion=True) as t:
        t.go("21Ash\r", "暂无猜测记录", "等你出招")
        frame = t.text().splitlines()
        assert next(i for i, line in enumerate(frame) if "暂无猜测记录" in line) < next(
            i for i, line in enumerate(frame) if "搭档" in line)
        t.go("ABC\r", "再想一想", "01   ABC")
        t.go("125\r", "找到线索", "02   125")
        t.go("1F2\r", "破译成功", "再来一局")
        east = west = False
        deadline = time.monotonic() + 1.5
        while time.monotonic() < deadline and not (east and west):
            frame = t.text()
            lines = frame.splitlines()
            west |= any("✧" in line[:36] for line in lines)
            east |= any("✧" in line[-36:] for line in lines)
            time.sleep(0.04)
        assert east and west, f"烟花应覆盖结算画面两侧\n{frame}"
        t.expect("正确答案  1F2", "再来一局")
        t.expect("破译成功", absent=("✧", "✶"))
        t.go("\x1b", "榜单与回放")
    with tempfile.TemporaryDirectory() as quiet:
        with game(Path(quiet), 88, 27) as t:
            t.go("21Ash\r125\r", "找到线索")
            t.go("1F2\r", "破译成功", "正确答案  1F2", absent=("✧", "✶"))
            time.sleep(0.6)
            assert "✧" not in t.text() and "✶" not in t.text()
            t.go("\x1b", "榜单与回放")
    print("PASS 搭档位于猜测记录下方、表情随反馈切换、胜利烟花与精简动效")


def test_startup(directory):
    with game(directory, 88, 27, motion=True, intro=True) as t:
        t.expect("ARCADE SYSTEM", "载入加密字符", absent=("榜单与回放",))
        t.expect("PRESS ANY KEY", absent=("榜单与回放",))
        t.go("", "榜单与回放")
    with game(directory, 88, 27, motion=True, intro=True) as t:
        t.expect("ARCADE SYSTEM", "载入加密字符", absent=("榜单与回放",))
        t.expect("榜单与回放", "密码破译")
    print("PASS 启动解码画面、任意键跳过和自动进入大厅")


if __name__ == "__main__":
    if not hasattr(kernel, "CreatePseudoConsole"):
        raise SystemExit("当前 Windows 未提供 ConPTY。")
    if not EXE.is_file():
        raise SystemExit("请先运行 build.ps1。")
    with tempfile.TemporaryDirectory() as tmp:
        test_replay_controls(Path(tmp))
    for check_case in (test_challenges, test_profiles, test_companion_and_fireworks, test_startup):
        with tempfile.TemporaryDirectory() as tmp:
            check_case(Path(tmp))
    for w, h, motion in [(40, 16, False), (88, 27, True)]:
        with tempfile.TemporaryDirectory() as tmp:
            test_matches(Path(tmp), w, h, motion)
