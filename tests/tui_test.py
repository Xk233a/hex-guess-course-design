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
        if (self.width, self.height) == (width, height):
            return
        before = len(self.chunks)
        result = resize(self.console, Coord(width, height))
        assert result == 0, f"ResizePseudoConsole failed: {result:#x}"
        self.width, self.height = width, height
        # 调整尺寸是异步的，不能按新宽度解析上一次绘制的同名菜单。
        deadline = time.monotonic() + 5
        while b"\x1b[2J" not in b"".join(self.chunks[before:]):
            if time.monotonic() >= deadline:
                raise AssertionError(f"调整到 {width}×{height} 后未重绘")
            time.sleep(0.01)

    def send(self, keys):
        data = keys.encode("utf-8")
        written = os.write(self.writer, data)
        assert written == len(data)

    def click(self, x, y):
        self.send(f"\x1b[<0;{x};{y}M\x1b[<0;{x};{y}m")

    def frame(self, colors=False):
        # 按实际终端列处理中文。像素回归还需要区分半块字符的前景和背景。
        data = b"".join(self.chunks).decode("utf-8", errors="replace")
        data = re.sub(r"\x1b\][^\x07]*\x07", "", data)
        data = data.rsplit("\x1b[2J", 1)[-1]
        fg = bg = None
        blank = (" ", None, None) if colors else " "
        cells = [[blank] * self.width for _ in range(self.height)]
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
                    cells[y][x] = (char, fg, bg) if colors else char
                    if size == 2:
                        cells[y][x + 1] = ("", fg, bg) if colors else ""
                x += size
            elif colors and cmd == "m":
                values = [int(n or 0) for n in params.split(";")]
                while values:
                    code = values.pop(0)
                    if code in (38, 48) and len(values) >= 4 and values[0] == 2:
                        rgb, values = tuple(values[1:4]), values[4:]
                        if code == 38:
                            fg = rgb
                        else:
                            bg = rgb
                    elif code == 0:
                        fg = bg = None
                    elif code == 39 or 30 <= code <= 37 or 90 <= code <= 97:
                        fg = None
                    elif code == 49 or 40 <= code <= 47 or 100 <= code <= 107:
                        bg = None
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
                        cells[y][col] = (" ", fg, bg) if colors else " "
        return cells

    def text(self):
        return "\n".join("".join(row) for row in self.frame())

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
        # 从二级菜单进入回放，再连续打开说明、对照表和设置。
        t.go("51r\r", "第 1/3 步", "玩家20")
        t.go("\x1bOP", "玩法说明", "1  操作")
        t.go("\x1bOQ", "十六进制对照")
        t.go("\x1b[21~", "声音与动效")
        for title in ("十六进制对照", "玩法说明", "第 1/3 步", "对局回放", "分类榜", "0  返回大厅", "密码破译"):
            t.go("\x1b", title)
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
        t.go("51", "单局 · 简单", "Player", "102")
        t.go("\x1b[C", "单局 · 困难", "本组暂无")
        t.go("\x1b", "榜单与回放", "0  返回大厅", "切换玩家")
        t.go("0", "5 榜单与回放", "经典猜数")
        t.go("31", "P1  Player", "P2 改名")
        t.go("\t\tBob\r2", "P2  Bob", "◆ 2 三局两胜")
        t.go("\r", "第1局", "P1")
        t.go("F80\r", "玩家 2 已准备", absent=("F80", "搭档", "▐"))
        assert "F80" not in path.read_text(encoding="utf-8")
        t.go("\r", "第1局", "P2", "等你出招", absent=("▐",))
        t.go("125\r10A\r", "1 : 0", "下一局 P2")
        t.go("\r", "第2局", "P2", "1:0")
        t.go("125\r7F9\r", "玩家 1 已准备", absent=("7F9", "125"))
        t.go("\r", "第2局", "P1", "1:0")
        t.go("8A5\r", "2 : 0", "系列赛冠军", "Player")
        assert len(path.read_text(encoding="utf-8").splitlines()) == 5
        assert "games=3" in (directory / "profile.txt").read_text(encoding="utf-8")
        t.go("\x1b", "榜单与回放")
        t.go("411\r", "机会 8/8")
        for secret in ("091", "761"):
            t.go(secret + "\r", "下一关")
            t.go("\r", "机会 8/8", absent=("下一关",))
        t.go("C41\r", "完成试炼")
        t.go("\x1b", "榜单与回放")
        assert "闯关三关·简单" in (directory / "leaderboard.txt").read_text(encoding="utf-8")
        before = {p: p.read_bytes() for p in directory.glob("*.txt")}
        t.go("31\t\tBob\r", "开始对战", "P2  Bob")
        t.go("1\r", "机会 8/8")
        t.go("/HINT\r" * 2 + "125\r" * 6, "玩家 2 已准备", absent=("125", "搭档", "▐"))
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
        click_label(t, "帮助与教学", "新手教学", "十六进制表")
        click_label(t, "新手教学", "输入 3BF")
        t.go("ABC\r", "检查一下", "机会 8/8", "按示例再试一次")
        t.go("3BF\r", "第 2/3 步", "错位", "找到线索", absent=("按示例再试一次",))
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
        t.go("\r", "机会 7/8", "已恢复存档", "找到线索", absent=("▐",))
        t.go(answer + "\r", "首次成绩", "连续完成 1 天")
        t.go("\x1b", "榜单与回放")
        t.go("d", "今日首次成绩", "练习一局")
        t.go("\x1b", "榜单与回放")
        t.go("t\r", "机会 8/8", "限时连胜")
        t.go("1F2\rF80\r", "320分", "2连胜", "漂亮！")
        t.go("G", "检查一下", "机会 8/8", absent=("漂亮！",))
        t.go("/END\r", "限时结算", "总分 320", "连胜奖励 10")
        t.go("\x1b", "榜单与回放")
        assert len((directory / "replays.txt").read_text(encoding="utf-8").splitlines()) == 3
    print("PASS 鼠标教学、切换宽度、每日续玩与限时连胜")


def test_profiles(directory):
    settings = "\x1b[21~"
    with game(directory, 40, 16) as t:
        t.go("p2Ana\r", "榜单与回放", "Ana")
        t.go(settings + "tfm", "◆ 青绿", "闪烁 关", "◆ 白天模式")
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
        t.go(settings, "◆ 蓝紫", "闪烁 开", "◆ 黑夜模式")
        t.go("ttm", "◆ 黑白", "◆ 白天模式")
        t.go("\x1b", "榜单与回放")
        assert path.read_bytes() == before
    with game(directory, 40, 16, players=True) as t:
        t.go("2", "榜单与回放", "Ana")
        t.go(settings, "◆ 青绿", "闪烁 关", "◆ 白天模式")
        t.go("\x1b", "榜单与回放")
        t.go("c", "存档续玩", "机会 7/8")
        t.go("1", "已恢复存档", "机会 7/8", "找到线索", absent=("▐",))
        assert not path.exists()
        t.go("2\r", "破译成功", "140  分")
        t.go("\x1b", "榜单与回放")
    assert not (directory / "profile.txt").exists()
    assert not (directory / "tui-settings.txt").exists()
    print("PASS 档案选择、主题隔离、存档覆盖取消及跨进程恢复输入框")


def companion_pixels(t):
    # 只取右侧记录下方的半块像素，排除提示文字、边缘光效和左侧数字。
    pixels = {}
    margin = 3 if t.width >= 78 else 1
    left = t.width - margin - max(16, (t.width - 2 * margin) * 2 // 5)
    # 宽屏下工具栏上方还有一行画布，光波退去后会重新绘出波纹。
    wide = t.width - 2 * margin >= 70 and t.height >= 21
    for y, row in enumerate(t.frame(colors=True)):
        if 6 <= y < t.height - (4 if wide else 3):
            for x in range(left, t.width - margin):
                char, fg, bg = row[x]
                if char in ("▀", "█"):
                    pixels[x, y * 2] = fg
                    pixels[x, y * 2 + 1] = fg if char == "█" else bg
    assert len(pixels) >= 100, f"搭档头像缺失\n{t.text()}"
    return pixels


def expect_pulse(t, clue=False):
    t.expect("▌", "▐")
    frame = t.frame(colors=True)
    edges = [row for row in frame if row[0][0] == "▌" and row[-1][0] == "▐"]
    assert len(edges) >= t.height - 2, "光效没有覆盖上下四角"
    # 验证光波进入面板内部，防止回退为仅在边框或提示行变色。
    lit = 0
    for row in frame[t.height // 4:3 * t.height // 4]:
        for _, _, rgb in row[t.width // 4:3 * t.width // 4]:
            if rgb and (rgb[2] > rgb[0] > rgb[1] if clue else rgb[0] > rgb[2] > rgb[1]):
                lit += 1
    assert lit >= 12, f"未检测到{'蓝紫' if clue else '红色'}光波"


def test_arena_feedback(directory):
    with game(directory, 80, 24, motion=True) as t:
        t.go("21Ash\r", "暂无猜测记录", "等你出招")
        idle = companion_pixels(t)
        t.go("AA1\r", "互不相同", "机会 8/8", "检查一下")
        expect_pulse(t)
        worry = companion_pixels(t)
        t.go("\x7f\x7f\x7fABC\r", "再想一想", "01   ABC", "0 位正确")
        expect_pulse(t)
        miss = companion_pixels(t)
        t.expect("再想一想", absent=("▌", "▐"))
        time.sleep(1.05)  # 旧逻辑在提交约 1.8 秒后悄悄恢复待机表情。
        assert "再想一想" in t.text() and companion_pixels(t) == miss
        t.go("125\r", "找到线索", "02   125", "1 位正确")
        expect_pulse(t, clue=True)
        clue = companion_pixels(t)
        faces = [idle, worry, miss, clue]
        for i, first in enumerate(faces):
            for second in faces[:i]:
                changed = sum(first[p] != second[p] for p in first.keys() & second.keys())
                assert changed >= 16, f"两种搭档表情只改变了 {changed} 个像素"
        t.go("125\r", "猜过了哦", "已猜过", "扣 3 分")
        expect_pulse(t)
        t.go("\x1b[17~", "进度已保存")  # F6
        t.go("c1", "已恢复存档", "猜过了哦", absent=("▐",))
        t.go("G", "检查一下", "不支持这个字符")
        expect_pulse(t)
        t.go("\x1b[21~", "声音与动效", absent=("▐", "猜过了哦"))
        t.go("f\x1b", "检查一下", absent=("▐",))
        t.go("ABC\r", "ABC 已猜过", absent=("▌", "▐"))
        t.go("/RESTART\r", "等你出招", "机会 8/8", absent=("▐", "已猜过"))
        assert companion_pixels(t) == idle
        t.go("/MENU\r", "榜单与回放")
    print("PASS 80×24 头像像素差异、反馈持续时间、全屏光波、关闭闪烁与重开清理")


def test_classic_feedback(directory):
    with game(directory, 40, 16, motion=True) as t:
        t.go("1", "经典猜数", "等你出招")
        idle = companion_pixels(t)
        t.go("0\r", "太小了", "再想一想")
        expect_pulse(t)
        assert companion_pixels(t) != idle
        t.go("9\r", "太大了", "再想一想")
        t.go("3\r", "破译成功", "正确答案  3", absent=("▐",))
        t.go("\x1b", "榜单与回放")
        t.resize(88, 27)
        t.go("42", "4-2", "经典十六进制", "等你出招")
        t.go("\r", "需要输入三位", "检查一下")
        expect_pulse(t)
        # 密码三位不重复，经典模式输入 000 永远不会猜中。
        t.go("000\r" * 8, "机会耗尽", "再来一局")
        expect_pulse(t)
        t.expect("正确答案", absent=("▌", "▐", "✧", "✶"))
        t.go("\x1b", "榜单与回放")
    print("PASS 40×16 搭档、经典偏大偏小、经典 HEX 输入错误与失败结算")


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
            t.go("21Ash\rABC\r", "再想一想", absent=("▌", "▐"))
            miss = companion_pixels(t)
            t.go("125\r", "找到线索", absent=("▌", "▐"))
            assert companion_pixels(t) != miss
            t.go("1F2\r", "破译成功", "正确答案  1F2", absent=("✧", "✶"))
            time.sleep(0.6)
            assert "✧" not in t.text() and "✶" not in t.text()
            t.go("\x1b", "榜单与回放")
    print("PASS 搭档位于猜测记录下方、表情随反馈切换、胜利烟花与精简动效")


def locate(t, label, last=False):
    """返回实际控制台的零基列和行，中文后的空延续格也占一列。"""
    cells = t.frame()
    for y in (reversed(range(t.height)) if last else range(t.height)):
        row = cells[y]
        line = "".join(row)
        if label in line:
            start = line.index(label)
            return [x for x, c in enumerate(row) if c][start], y
    raise AssertionError(f"找不到 {label}\n{t.text()}")


def click_label(t, label, *words):
    x, y = locate(t, label)
    t.click(x + 1, y + 1)
    t.expect(*words)


def check_paper(t, *labels):
    def luminance(rgb):
        channels = [v / 255 for v in rgb]
        linear = [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in channels]
        return sum(v * w for v, w in zip(linear, (0.2126, 0.7152, 0.0722)))

    cells = t.frame(colors=True)
    for row in (cells[0], cells[-1]):
        for x in (0, -1):
            bg = row[x][2]
            assert bg and min(bg) >= 180, ("清屏或缩放后留有暗色边角", bg)
            if t.width > 160 or t.height > 56:
                assert bg == (255, 255, 255), "超出画布的区域应当清空"
    for label in labels:
        x, y = locate(t, label)
        _, fg, bg = cells[y][x]
        assert fg and bg, (label, fg, bg)
        lo, hi = sorted((luminance(fg), luminance(bg)))
        assert (hi + 0.05) / (lo + 0.05) >= 4.5, (label, fg, bg)


def test_day_night(directory):
    path = directory / "tui-settings.txt"
    old = b"version=2\ntheme=1\nvolume=40\nflash=0\n"
    path.write_bytes(old)
    with game(directory, 40, 16) as t:
        t.go("\x1b[21~", "◆ 黑夜模式", "◆ 青绿", "音量 40%", "闪烁 关")
        assert path.read_bytes() == old
        click_label(t, "◇ 白天模式", "◆ 白天模式", "◆ 青绿")
        check_paper(t, "◆ 白天模式", "音量 40%", "◆ 青绿")
        t.go("t", "◆ 黑白", "◆ 白天模式")
        colors = {c for row in t.frame(True) for _, fg, bg in row for c in (fg, bg) if c}
        assert len(colors) >= 6 and all(r == g == b for r, g, b in colors)
        check_paper(t, "◆ 黑白", "闪烁 关")
        t.go("M", "◆ 黑夜模式", "◆ 黑白")
        assert max(t.frame(True)[0][0][2]) < 40
        t.go("t\x1b", "切到白天", "密码破译")
        t.go("m", "切到黑夜", "密码破译")
        for w, h in ((40, 16), (80, 24), (168, 60), (100, 36)):
            t.resize(w, h)
            t.expect("切到黑夜", "密码破译", "榜单与回放", "F10 设置")
            check_paper(t, "密码破译", "榜单与回放", "切到黑夜", "F10 设置")
            x, y = locate(t, "密码破译")
            cells = t.frame(True)
            assert cells[y][x][1] == (255, 255, 255) and cells[y][x][2] != cells[y][x + 6][2]
        click_label(t, "切到黑夜", "切到白天")
        assert t.frame(True)[0][0][2] == (12, 17, 42)
        click_label(t, "切到白天", "切到黑夜")
        t.go("\r", "选择难度")  # 点击昼夜开关不抢走菜单焦点。
        t.go("\x1b", "榜单与回放")
    assert "light=1" in path.read_text(encoding="utf-8")
    with game(directory, 80, 24) as t:
        check_paper(t, "密码破译", "切到黑夜")
        t.go("\x1b[21~", "◆ 白天模式", "◆ 蓝紫", "音量 40%", "闪烁 关")
        click_label(t, "◇ 黑夜模式", "◆ 黑夜模式")
        t.go("\x1b", "切到白天", "榜单与回放")
    assert "light=0" in path.read_text(encoding="utf-8")
    print("PASS 旧版设置兼容、三种主题的昼夜切换、对比度、缩放重绘及重启恢复")


def test_modern_hall(directory):
    direct = ("经典猜数", "密码破译", "双人对战")
    groups = ("4 更多玩法", "5 榜单与回放", "6 帮助与教学")
    names = direct + groups + ("0  退出",)
    with game(directory, 40, 16) as t:
        t.resize(38, 15)
        t.expect("请扩大窗口至 40×16", absent=names)
        t.send("2")  # 窗口过小时不得误选隐藏的菜单。
        time.sleep(0.2)
        t.expect("请扩大窗口至 40×16", absent=("选择难度",))
        for w, h in ((40, 16), (56, 23), (80, 24), (160, 56), (100, 36)):
            t.resize(w, h)
            t.expect(*names, "F10 设置", absent=("D 每日", "个人档案", "经典 HEX", "新手教学"))
            cells = t.frame(colors=True)
            positions = [locate(t, s) for s in direct]
            for i, (x, y) in enumerate(positions):
                assert cells[y][x - 4][0] == str(i + 1), (w, h, direct[i], t.text())
                if i:
                    assert x == positions[i - 1][0] and y > positions[i - 1][1]
            positions2 = [locate(t, s) for s in groups]
            assert len({y for _, y in positions2}) == 1 and positions2 == sorted(positions2)
            assert positions[-1][1] < positions2[0][1] < locate(t, names[-1])[1]
            x, y = positions[1]
            _, fg, bg = cells[y][x]
            assert fg and bg and sum(bg) > sum(fg) + 300 and bg != cells[y][x + 6][2]
            if w >= 56:
                sky = {rgb for row in cells[4:] for _, _, rgb in row[w * 2 // 3:] if rgb}
                assert len(sky) >= 16, f"夜景或立绘丢失 {w}×{h}"
            # 右边缘和左边缘是同一个渐变画布，保留右下立绘和海面。
            assert len({row[0][2] for row in cells if row[0][2]}) >= 8
            assert len({c[2] for c in cells[0] if c[2]}) >= 8
        t.go("\x1b[A", "从 0 到 9")
        t.go("\x1b[B\x1b[B", "同屏轮流猜")
        t.go("\x1b[B\x1b[C\r", "新手教学", "十六进制表", "玩法说明")
        t.go("\x1b[B\r", "十六进制对照", "BIN")
        t.go("\x1b", "0  返回大厅", "十六进制表")
        t.go("\r", "十六进制对照", "BIN")  # 返回后保留第二项焦点。
        t.go("\x1b", "0  返回大厅")
        t.go("0", "榜单与回放")
        click_label(t, "F10 设置", "◆ 蓝紫", "音量 70%")
        click_label(t, "◇ 青绿", "◆ 青绿")
        click_label(t, "◇ 黑白", "◆ 黑白")
        colors = {v for row in t.frame(True) for _, fg, bg in row for v in (fg, bg) if v}
        assert len(colors) >= 6 and all(r == g == b for r, g, b in colors)
        click_label(t, "◇ 蓝紫", "◆ 蓝紫")
        click_label(t, "F10 返回", "密码破译")
        click_label(t, "密码破译", "选择难度", "8 次机会", "5 次机会")
        click_label(t, "2  困难", "输入名称")
        t.resize(40, 16)
        t.expect("输入名称")
        longest = "abcdefghijklmnopqrstuvwxyz12345"
        t.go(longest, longest + "▏")
        t.go("\x1b[3~", "输入名称", absent=(longest,))  # Delete
        t.go("Ash\r", "机会 5/5", "无提示", "等你出招")
        t.go("/MENU\r", "榜单与回放")
    print("PASS 不同尺寸的菜单顺序、渐变对比度、夜景、键盘导航和点击切换主题及难度")


def test_scenery(directory):
    def inks(cells, left, right, top, bottom):
        return {v for row in cells[top:bottom] for char, fg, bg in row[left:right]
                for v in (fg if char.strip() else None, bg if char != "█" else None) if v}

    with game(directory, 100, 36) as t:
        for light in (False, True):
            if light:
                t.go("m", "切到黑夜", "密码破译")
            home = t.frame(True)
            # 右侧沿用整屏天空，在角色旁边仍能看到湖面和渐变。
            ring = (255, 203, 112) if light else (255, 243, 196)
            assert ring in inks(home, 55, 97, 4, 14)
            assert len({row[96][2] for row in home[4:]}) >= 15
            t.go("3", "选择难度", "8 次机会", "5 次机会")
            cards = t.frame(True)
            lake, lava = inks(cards, 3, 49, 9, 25), inks(cards, 51, 97, 9, 25)
            assert len(lake) >= 25 and len(lava) >= 25
            assert (71, 155, 238) in lake - lava and (255, 87, 41) in lava - lake
            t.go("1", "P1 改名", "P2 改名", "开始对战")
            duel = t.frame(True)
            cat, bunny = inks(duel, 6, 47, 15, 22), inks(duel, 53, 94, 15, 22)
            assert (56, 152, 184) in cat - bunny and (197, 79, 145) in bunny - cat
            assert ring in inks(duel, 50, 97, 4, 9)
            t.go("\x1b", "经典猜数", "密码破译")
    print("PASS 昼夜共享背景、星环、湖畔与火山插画及双人角色区分")


def test_nested_menus(directory):
    menus = {
        "4": ("三关试炼", "经典 HEX", "每日挑战", "限时连胜", "存档续玩"),
        "5": ("排行榜", "对局回放", "个人档案", "切换玩家"),
        "6": ("新手教学", "十六进制表", "玩法说明"),
    }
    with game(directory, 40, 16) as t:
        for number, labels in menus.items():
            t.go(number, "0  返回大厅", *labels, absent=("经典猜数", "密码破译"))
            cells = t.frame()
            for index, label in enumerate(labels, 1):
                x, y = locate(t, label)
                assert cells[y][x - 4] == str(index), (label, t.text())
            # 不在当前组内的数字不会穿透到大厅，M 仍可切换模式。
            t.go("6m", "切到黑夜", "0  返回大厅", *labels)
            t.go("m", "切到白天", "0  返回大厅", *labels)
            t.go("0", "密码破译", "榜单与回放")
        # 同一数字由所在菜单解释，0 只从分组页退回大厅。
        for keys, label in (("41", "选择难度"), ("43", "开始挑战"), ("44", "60 秒"),
                            ("45", "暂无存档"), ("51", "分类榜"), ("52", "暂无回放"),
                            ("53", "个人档案"), ("54", "新建档案"),
                            ("62", "十六进制对照"), ("63", "1  操作")):
            t.go(keys, label, "-".join(keys), absent=("0  返回大厅", "经典猜数"))
            t.go("\x1b", "0  返回大厅", *menus[keys[0]])
            t.go("0", "密码破译", "经典猜数")
        t.go("61", "6-1", "新手教学", "输入 3BF")
        t.go("/MENU\r", "密码破译", "经典猜数")
        # 窄屏下成就列表会折叠，结算提示也必须指向当前的个人档案入口。
        t.go("21Ash\r1F2\r", "破译成功", "大厅 5 → 3 查看", absent=("按 8 查看",))
        t.go("\x1b", "密码破译")
        t.go("53", "5-3", "个人档案", "◆ 初次破译")
        t.go("\x1b", "0  返回大厅", "排行榜")
        t.go("0", "更多玩法", "密码破译")
        t.resize(100, 36)
        t.expect("更多玩法")
        click_label(t, "更多玩法", "三关试炼", "存档续玩")
        click_label(t, "存档续玩", "暂无存档")
        click_label(t, "Esc  返回", "0  返回大厅", "限时连胜")
        click_label(t, "F10 设置", "声音与动效")
        click_label(t, "F10 返回", "0  返回大厅", "限时连胜")
        t.go("\r", "4-5", "暂无存档")
        t.go("\x1b", "0  返回大厅", "限时连胜")
        click_label(t, "返回大厅", "榜单与回放", "经典猜数")
        t.go("\r", "0  返回大厅", "存档续玩")
        t.go("0", "经典猜数")
    print("PASS 主菜单与三组子菜单独立编号、点击、数字直达和逐级返回")


def test_duel_lobby(directory):
    with game(directory, 100, 36) as t:
        t.go("31", "双人对战", "P1  玩家1", "P2  玩家2", "VS", "P1 改名", "P2 改名", "开始对战")
        first, second = locate(t, "P1 改名"), locate(t, "P2 改名")
        assert first[1] == second[1] and first[0] < locate(t, "VS")[0] < second[0]
        assert not list(directory.glob("*.txt"))
        click_label(t, "P2 改名", "P2 保存", "玩家1")
        t.go("Lee2", "Lee2▏", "玩家1", "◆ 1 单场")  # 编辑数字不能切换赛制。
        click_label(t, "P1 改名", "P1 保存", "P2  Lee2")
        t.go("小星\x7f月", "小月▏", "Lee2")
        t.go("\x1b[21~", "声音与动效")
        t.go("\x1b", "小月▏", "P2  Lee2")
        t.resize(40, 16)
        t.expect("小月▏", "P2  Lee2", "开始对战", "返回主菜单")
        t.go("\t", "P1  小月", "P2 保存")
        t.go("临时\x1b", "P2  Lee2", "P1  小月", absent=("临时",))
        t.go("\t" + "星" * 10 + "9X", "星星星9▏", "名称已达到长度上限", absent=("X▏", "�"))
        t.go("\r", "P1  …星星星星9", "P2  Lee2")
        t.resize(100, 36)
        t.expect("P1  " + "星" * 10 + "9", "P2  Lee2", absent=("�",))
        t.resize(40, 16)
        t.expect("P1  …星星星星9", "返回主菜单")
        click_label(t, "返回主菜单", "密码破译")
        assert not list(directory.glob("*.txt"))
        t.go("32\tAlex\talex\r\r", "两位玩家的名字需要不同", "P2 保存", absent=("机会 5/5",))
        click_label(t, "P2 保存", "P2 改名")
        t.go("\t\tP2", "P2▏", "P1  Alex")
        click_label(t, "三局两胜", "◆ 2 三局两胜", "P2  P2")
        click_label(t, "开始对战", "第1局", "P1", "Alex", "机会 5/5")
        path = directory / "profile.txt"
        before = path.read_bytes()
        assert b"name=Alex" in before
        t.go("/MENU\r", "密码破译", "Alex")
        t.go("31\tNova\tMoon", "Moon▏", "P1  Nova")
        click_label(t, "开始对战", "机会 8/8", "Nova")
        t.go("/MENU\r", "密码破译", "Alex")
        assert before == path.read_bytes()
        t.go("pg", "访客模式", "密码破译")
        files = {p: p.read_bytes() for p in directory.glob("*.txt")}
        t.go("31\t甲\t乙\r\r", "机会 8/8", "玩家 1")
        t.go("012\r" * 8, "玩家 2 已准备", "回合已封存", absent=("012",))
        t.go("\r", "玩家 2", "乙", "等你出招", absent=("回合已封存",))
        t.go("012\r" * 8, "双人对战结果", "甲", "乙")
        t.go("\r", "P1  甲", "P2  乙", "开始对战")
        t.go("\x1b", "密码破译")
        assert files == {p: p.read_bytes() for p in directory.glob("*.txt")}
    print("PASS 双人同屏改名、重名校验、输入保留、开局与重赛、档案和访客隔离")


def keypad_cells(t):
    keys = {}
    for y, row in enumerate(t.frame(colors=True)):
        visible = [(x, c, bg) for x, (c, _, bg) in enumerate(row) if c and c in "0123456789ABCDEF"]
        if "".join(c for _, c, _ in visible[:8]) in ("01234567", "89ABCDEF"):
            keys.update((c, (x, y, bg)) for x, c, bg in visible[:8])
    assert len(keys) == 16, t.text()
    return keys


def test_daylight_play(directory):
    (directory / "tui-settings.txt").write_bytes(b"light=1\n")
    with game(directory, 100, 36, motion=True, intro=True) as t:
        x, y = locate(t, "ARCADE SYSTEM")
        assert t.frame(True)[y][x][2] == (255, 255, 255)
        t.go(" ", "切到黑夜", "榜单与回放")
        t.go("21Ash\rABC\r", "再想一想", "01   ABC")
        expect_pulse(t)
        miss = companion_pixels(t)
        t.go("125\r", "找到线索", "02   125")
        expect_pulse(t, clue=True)
        t.expect("1 位正确", "1 位错位", absent=("▌", "▐"))
        assert companion_pixels(t) != miss
        check_paper(t, "猜测历史", "+ 正确", "o 错位", "- 排除", "提交")
        keys = keypad_cells(t)
        assert len({keys[d][2] for d in "125F"}) == 4
        t.go("1F/M", "> /M", "切到黑夜")
        click_label(t, "切到黑夜", "切到白天", "> /M", "02   125")
        t.go("\x1b[21~m", "◆ 白天模式")
        t.go("\x1b", "切到黑夜", "> /M", "02   125")
        t.go("\x1b", "当前猜测", absent=("> /M",))
        t.go("2\r", "破译成功", "正确答案  1F2", "✧")
        check_paper(t, "破译成功", "再来一局")
        t.go("\x1b", "榜单与回放")
        t.go("31\t\tBob\r2\r", "第1局", "P1")
        t.go("F80\r", "玩家 2 已准备", absent=("F80", "搭档", "▐"))
        check_paper(t, "玩家 2 已准备")
        click_label(t, "切到黑夜", "切到白天", "玩家 2 已准备")
        t.go("\r", "P2", "等你出招", absent=("F80",))
        t.go("/MENU\r", "榜单与回放")
    print("PASS 白天开场、光波、表情和烟花，局内切换保留输入、指令、历史及双人交接隐私")


def test_keypad_clues(directory):
    with game(directory, 100, 36) as t:
        t.go("21Ash\r", "当前猜测", "等你出招")
        keys = keypad_cells(t)
        assert len({key[2] for key in keys.values()}) == 1, "开局不能提前显示任何线索"
        for digit in "125":
            x, y, _ = keys[digit]
            t.click(x + 1, y + 1)
        click_label(t, "提交", "01   125", "找到线索", "1 位正确", "1 位错位")
        keys = keypad_cells(t)
        assert len({keys[d][2] for d in "125F"}) == 4, "正确、错位、排除和未猜应分色"
        assert keys["F"][2] == keys["0"][2], "未猜中的答案字符不能提前高亮"
        t.go("/HINT\r", "已知 F", "提示 1/2", "已揭示第 2 位")
        keys = keypad_cells(t)
        assert keys["1"][2] == keys["F"][2] != keys["0"][2]
        assert len({keys[d][2] for d in "1250"}) == 4, "错位的 2 尚未定位"
        t.go("/HINT\r", "已知 2", "提示 0/2", "已揭示第 3 位")
        t.resize(40, 16)
        t.expect("已知 F", "搭档", "提交", "F10 设置", absent=("当前猜测",))
        keys = keypad_cells(t)
        assert keys["1"][2] == keys["F"][2] == keys["2"][2], "第二次提示后 2 也应变为已知"
        assert len({keys[d][2] for d in "150"}) == 3
        t.go("/RESTART\r", "等你出招", "机会 8/8", absent=("已知 F",))
        assert len({key[2] for key in keypad_cells(t).values()}) == 1
        t.go("/MENU\r", "榜单与回放")
        # 经典 HEX 会独立播种。000 不能全对，但可能恰好有一位正确。
        t.go("42000\r", "位置和值均正确", "机会 7/8")
        frame = t.text()
        assert ("0 位" in frame and "再想一想" in frame) or ("1 位" in frame and "找到线索" in frame)
        assert len({key[2] for key in keypad_cells(t).values()}) == 1, "经典 HEX 不公开逐位信息"
        t.go("\x1b", "放弃当前回合")
        t.go("\x1b[C\r", "榜单与回放")
    print("PASS 点击数字键和提交、公开线索着色、提示、缩放、重开和经典玩法隔离")


def test_command_palette(directory):
    with game(directory, 100, 36) as t:
        t.go("21Ash\r1", "当前猜测", "机会 8/8")
        click_label(t, "/ 指令", "HINT", "TABLE", "HELP", "RESTART", "SAVE", "MENU")
        click_label(t, "MENU", "> /MENU", "机会 8/8")
        click_label(t, "清空", "> /_", "机会 8/8")
        t.go("\x1b", "当前猜测", absent=("> /MENU",))
        t.go("/", "输入指令")
        click_label(t, "STATUS", "> /STATUS")
        click_label(t, "执行 ↵", "本局记录", "已用机会 0/8")
        t.go("\x1b", "机会 8/8")
        t.resize(40, 16)
        t.expect("指令", "存档", "提交")
        click_label(t, "指令", "HINT", "TABLE", "HELP", "RESTART", "SAVE", "MENU", "STATUS")
        t.go("ABCDEFGHIJKLMNOPQRS", "/ABCDEFGHIJKLMNOPQRS_")
        click_label(t, "HINT", "> /HINT", "机会 8/8")
        click_label(t, "执行", "已知 1", "机会 7/8")
        t.go("F2", "1      F      2")
        # 同一行的工具按钮之间允许透出背景像素，定位最下方的“记录”。
        x, y = locate(t, "记录", last=True)
        t.click(x + 1, y + 1)
        t.expect("本局记录", "已用机会 1/8")
        t.go("\x1b", "已知 1", "提交")
        t.go("\r", "破译成功", "正确答案  1F2")  # 清空指令不清除首位，退出记录页后回车仍能提交。
        t.go("\x1b", "榜单与回放")
        t.go("t\r/", "END", "STATUS", absent=("SAVE", "RESTART", "MENU"))
        click_label(t, "END", "> /END", "机会 8/8")
        t.go("\r", "限时结算")
        t.go("\x1b", "榜单与回放")
    print("PASS 鼠标选择指令、确认执行、保留输入与限时指令筛选")


def test_guess_editor(directory):
    up, down, end = "\x1b[A", "\x1b[B", "\x1b[F"
    undo, delete, save, table = "\x1a", "\x1b[3~", "\x1b[17~", "\x1bOQ"
    with game(directory, 40, 16) as t:
        t.go("21Ash\r125\r", "01  125  +o-", "1      2      5")
        x, y = locate(t, "1      2      5")
        t.click(x + 8, y + 1)  # 选中刚提交的第二格，保留首尾两位。
        t.go("F", "1      F      5", "Ctrl+Z 恢复草稿", "机会 7/8")
        t.go(undo, "1      2      5", absent=("Ctrl+Z 恢复草稿",))
        t.go("ABC\r", "02 ABC ---", "机会 6/8")
        t.go(delete + "1", "1      ·      ·", "机会 6/8")
        t.go(up, "A      B      C", "Ctrl+Z 恢复草稿")
        t.go(up, "1      2      5", "01 125 +o-")
        t.go(down, "A      B      C", "02 ABC ---")
        t.go(down, "1      ·      ·", absent=("Ctrl+Z 恢复草稿",))
        click_label(t, "02 ABC ---", "A      B      C", "Ctrl+Z 恢复草稿")
        t.go(undo, "1      ·      ·", absent=("Ctrl+Z 恢复草稿",))
        t.go(end + "2", "1      ·      2")
        t.go("\r", "请输入完整的 3 位密码", "机会 6/8")
        t.go(save, "进度已保存", "榜单与回放")
    path = directory / "save-solo.txt"
    header = path.read_text(encoding="utf-8").splitlines()[0].split("|")
    assert header[0] == "S2" and header[-1] == "1_2", header
    with game(directory, 40, 16) as t:
        t.go("c1", "已恢复存档", "1      ·      2", "02 ABC ---", "机会 6/8")
        assert not path.exists(), "读取成功后应移除已恢复的手动存档"
        t.go(table, "十六进制对照")
        t.go("F\r", "1      F      2", "机会 6/8", absent=("十六进制对照",))
        t.go("\r", "破译成功", "正确答案  1F2")
        t.go("\x1b", "榜单与回放")
    # 历史只列首次猜测。改动重复猜测时，应保留屏幕上的相邻两位。
    with game(directory, 40, 16) as t:
        t.go("21125\rABC\r125\r", "已猜过", "1      2      5", "机会 5/8")
        x, y = locate(t, "1      2      5")
        t.click(x + 8, y + 1)
        t.go("F", "1      F      5", "01 125 +o-", "机会 5/8", absent=("A      F      C",))
        t.go(undo + save, "进度已保存", "榜单与回放")
    with game(directory, 40, 16) as t:
        t.go("c1", "已恢复存档", "1      2      5")
        t.go("\x1b[CF", "1      F      5", "01 125 +o-", "机会 5/8")
        t.go(end + "2\r", "破译成功", "正确答案  1F2")
        t.go("\x1b", "榜单与回放")
    # 旧档在猜中首位后仍用提示看了首位，续玩时须保留这次扣费。
    path.write_text("S1|0|0|0|0|0|0|1F\n"
                    "R1|2026-12-23 10:00|0|1|0|Ash|1F2|2|2|1:125|2:H\n", encoding="utf-8")
    with game(directory, 40, 16) as t:
        t.go("c1", "已恢复存档", "1      F      ·", "机会 6/8", "提示 1/2", absent=("已知 F",))
        t.go("\x1bOS", "已知 F", "已揭示第 2 位", "机会 5/8", "提示 0/2")
        t.go("2\r", "破译成功", "正确答案  1F2")
        t.go("\x1b", "榜单与回放")
    latest = (directory / "replays.txt").read_text(encoding="utf-8").splitlines()[0].split("|")
    assert latest[0] == "R2" and [s.split(":")[1] for s in latest[9:]] == ["125", "H1", "H2", "1F2"]
    print("PASS 点格改位、历史回填及撤销、F2 填入、含空位草稿与旧版存档续玩")


def test_history_viewport(directory):
    f1, f3, f4, esc = "\x1bOP", "\x1bOR", "\x1bOS", "\x1b"
    home, pgup = "\x1b[H", "\x1b[5~"
    with game(directory, 40, 16) as t:
        t.go("21Ash\r125\rABC\r456\r789\rACE\rBD6\rAE0\r", "机会 1/8", "搭档", "07 AE0 ---",
             "提示将消耗最后一次机会并结束本局")
        x, y = locate(t, "07 AE0 ---")
        for symbol, row in (("↑", "06 BD6 ---"), ("↓", "07 AE0 ---")):
            at = t.frame()[y].index(symbol, x)
            t.click(at + 1, y + 1)
            t.expect(row)
        t.go(f1, "玩法说明", "操作")
        t.go(f3, "本局记录", "已用机会 7/8", "05–07/07", "07   AE0")
        t.go(pgup, "02–04/07", "02   ABC", absent=("07   AE0",))
        t.go(home, "01–03/07", "1 正确", "2 错位")
        t.go("\r", "1      2      5", "Ctrl+Z 恢复草稿",
             absent=("玩法说明", "本局记录"))
        t.go(f3, "本局记录", "07   AE0")
        click_label(t, "06   BD6", "B      D      6", "Ctrl+Z 恢复草稿")
        t.go("\x1a", "07 AE0 ---", "A      E      0", absent=("Ctrl+Z 恢复草稿",))
        t.go(f4, "机会耗尽", "正确答案  1F2", "已用 8/8", "提示 1")
        t.go(esc, "榜单与回放")
    replay = (directory / "replays.txt").read_text(encoding="utf-8").strip().split("|")
    assert replay[0] == "R2" and replay[8] == "8" and replay[-1].endswith(":H2"), replay
    print("PASS 40×16 滚动按钮与翻页、帮助页叠加 F3、回填和末次提示结算")


def test_classic_history(directory):
    f3, esc = "\x1bOR", "\x1b"
    with game(directory, 40, 16) as t:
        t.go("21Ash\r125\r/MENU\r", "榜单与回放")
        t.go("1" + f3, "本局记录", "已猜 0 次", "候选范围 0–9", "暂无猜测记录",
             absent=("125", "已用机会"))
        t.go(esc, "经典猜数", "候选范围 0–9")
        t.go("0\r9\r", "候选范围 1–8", "02 9 偏大")
        # 前一局扩展玩法已经推进随机序列，这一局的答案是 1。
        t.go("2\r4\r", "候选只剩 1", "04 4 偏大")
        t.go(f3, "已猜 4 次", "候选只剩 1", "03    2", "04    4", absent=("125",))
        click_label(t, "03    2", "Ctrl+Z 恢复草稿", "候选只剩 1")
        t.go("1\r", "破译成功", "正确答案  1", "猜测次数  5")
        t.go(esc, "榜单与回放")
        t.go("42" + f3, "本局记录", "已用机会 0/8", "暂无猜测记录",
             absent=("候选只剩", "125", "04    4"))
        t.go(esc, "经典十六进制")
        t.go(esc, "放弃当前回合")
        t.go("\x1b[C\r", "榜单与回放")
    print("PASS 经典候选范围、记录回填与扩展及经典 HEX 之间的隔离")


def test_startup(directory):
    with game(directory, 40, 16, motion=True, intro=True) as t:
        t.click(1, 1)  # 开场画面的任意位置都能跳过。
        t.expect("榜单与回放", "密码破译", absent=("ARCADE SYSTEM",))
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
    for check_case in (test_challenges, test_profiles, test_arena_feedback, test_classic_feedback,
                       test_companion_and_fireworks, test_startup, test_modern_hall, test_keypad_clues,
                       test_command_palette, test_day_night, test_daylight_play, test_scenery,
                       test_nested_menus, test_duel_lobby, test_guess_editor, test_history_viewport,
                       test_classic_history):
        with tempfile.TemporaryDirectory() as tmp:
            check_case(Path(tmp))
    for w, h, motion in [(40, 16, False), (88, 27, True)]:
        with tempfile.TemporaryDirectory() as tmp:
            test_matches(Path(tmp), w, h, motion)
