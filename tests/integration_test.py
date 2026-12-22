#!/usr/bin/env python3
"""Hex Guess 课程设计集成测试（Windows / MinGW gcc）。"""

import itertools
import os
import pathlib
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
DEFAULT_EXE = ROOT / "build" / ("hex_guess.exe" if os.name == "nt" else "hex_guess")
EXE = pathlib.Path(os.environ.get("HEXGUESS_EXE", str(DEFAULT_EXE))).resolve()
POOL = "0123456789ABCDEF"


def c_rand_seq(seed_n):
    state = seed_n & 0xFFFFFFFF
    for _ in range(10000):
        state = (state * 214013 + 2531011) & 0xFFFFFFFF
        yield (state >> 16) & 0x7FFF


def secrets_for(seed):
    used = []
    seq = c_rand_seq(seed)
    for _ in range(100):
        x = next(seq) % 16
        if x not in used:
            used.append(x)
            if len(used) == 3:
                yield "".join(POOL[x] for x in used)
                used = []


def wrong_guesses(secret, count=8):
    result = []
    for chars in itertools.permutations(POOL, 3):
        guess = "".join(chars)
        if guess != secret.upper():
            result.append(guess)
            if len(result) == count:
                return result
    raise AssertionError("无法生成足够的错误猜测")


def run(seed, lines, data_dir, env_dir=None):
    payload = "\n".join(lines) + "\n"
    env = dict(os.environ)
    env["HEXGUESS_DATA_DIR"] = str(env_dir if env_dir is not None else data_dir)
    completed = subprocess.run(
        [str(EXE), "--seed", str(seed)],
        input=payload.encode("utf-8"),
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        cwd=str(data_dir),
        env=env,
    )
    output = completed.stdout.decode("utf-8", errors="replace")
    assert completed.returncode == 0, (completed.returncode, output)
    return output


def assert_ok(description):
    print("PASS", description)


def main():
    assert EXE.is_file(), f"找不到可执行文件: {EXE}，请先运行 build.ps1"

    with tempfile.TemporaryDirectory() as d:
        out = run(789, ["7", "TABLE", "STATUS", "foo", "0"], d)
        assert "对局内指令" in out and "BIN" in out and "个人统计" in out
        assert "无效菜单项" in out
        assert_ok("菜单指令和非法菜单输入")

    with tempfile.TemporaryDirectory() as d:
        s1 = next(secrets_for(123))
        out = run(123, ["2", "1", "Tester", s1, "8", "5", "0"], d)
        assert "破译成功" in out and "最终综合分  : 155" in out
        assert "最终综合分  : 155（段位：钻石）" in out
        assert "初次破译" in out and "极速专家" in out and "独立推理" in out
        assert "密码大师" in out and "|    1 | Tester" in out
        board = pathlib.Path(d, "leaderboard.txt").read_text(encoding="utf-8")
        profile = pathlib.Path(d, "profile.txt").read_text(encoding="utf-8")
        assert "155|1|0|0|0|简单模式|Tester" in board
        assert "wins=1" in profile and "best_score=155" in profile
        assert_ok("胜利、评分、成就、个人统计和排行榜")

        out = run(123, [
            "2", "1", "HINT", "HINT", "HINT", "STATUS", "AB", "GGG", "AAB",
            "", "123", "123", "MENU", "0",
        ], d)
        assert "提示次数已用完" in out
        assert "密码必须恰好为 3 个字符" in out
        assert "只允许 0-9、A-F" in out
        assert "三个字符不能重复" in out
        assert "重复猜测警告" in out
        assert "本次消耗 1 次机会并扣 3 分，不重复写入历史记录" in out
        assert_ok("提示、非法输入、重复猜测和 MENU 退出")

    with tempfile.TemporaryDirectory() as d:
        gen = secrets_for(456)
        s1, s2, s3 = next(gen), next(gen), next(gen)
        out = run(456, ["3", "1", "Adventurer", s1, s2, s3, "8", "5", "0"], d)
        assert "闯关成功：三关全部完成" in out
        assert "闯关英雄" in out
        assert "|    1 | Adventurer" in out
        assert "闯关三关" in out
        assert_ok("三关闯关、奖励和排行榜")

    with tempfile.TemporaryDirectory() as d:
        gen = secrets_for(2026)
        s1, s2, s3, s4 = next(gen), next(gen), next(gen), next(gen)
        lines = ["3", "1", "Reviver"] + wrong_guesses(s1) + ["Y", s2, s3, s4, "0"]
        out = run(2026, lines, d)
        assert "复活币已使用" in out
        assert "剩余复活币: 0" in out
        assert "闯关成功：三关全部完成" in out
        profile = pathlib.Path(d, "profile.txt").read_text(encoding="utf-8")
        assert "wins=3" in profile and "games=4" in profile
        assert_ok("复活币重试并完成三关")

    with tempfile.TemporaryDirectory() as d:
        s1 = next(secrets_for(3030))
        out = run(3030, ["3", "1", "NoRevive"] + wrong_guesses(s1) + ["N", "5", "0"], d)
        assert "闯关结束：未完成 3 关" in out
        assert "暂无成绩记录" in out
        assert_ok("放弃复活时安全结束且不写未完成成绩")

    with tempfile.TemporaryDirectory() as d:
        gen = secrets_for(999)
        s1, s2 = next(gen), next(gen)
        lines = ["4", "1", "Alice", "Alice", "Bob", s1, ""] + wrong_guesses(s2) + ["0"]
        out = run(999, lines, d)
        assert "双人对战结果" in out and "胜者：Alice" in out
        assert "对战冠军" in out
        board = pathlib.Path(d, "leaderboard.txt").read_text(encoding="utf-8")
        profile = pathlib.Path(d, "profile.txt").read_text(encoding="utf-8")
        assert "双人对战" in board and "Alice" in board
        assert "name=Alice" in profile and "wins=1" in profile
        assert "achievements=47" in profile
        assert_ok("双人对战、比较、档案和对战成就")

    with tempfile.TemporaryDirectory() as d:
        pathlib.Path(d, "leaderboard.txt").write_bytes(b"\x00\x01garbage\n")
        out = run(111, ["5", "0"], d)
        assert "暂无成绩记录" in out
        assert_ok("空或损坏的排行榜安全初始化")

    with tempfile.TemporaryDirectory() as d:
        bad_dir = pathlib.Path(d, "not_a_directory")
        bad_dir.write_text("x", encoding="utf-8")
        s1 = next(secrets_for(123))
        out = run(123, ["2", "1", "Tester", s1, "0"], d, env_dir=bad_dir)
        assert "无法写入个人统计文件" in out
        assert "无法写入排行榜文件" in out
        assert "破译成功" in out and "感谢游玩" in out
        assert_ok("文件写入失败有提示且程序不崩溃")

    with tempfile.TemporaryDirectory() as d:
        s1 = next(secrets_for(123))
        run(123, ["2", "1", "Tester", s1, "0"], d)
        s1 = next(secrets_for(456))
        run(456, ["2", "1", "HINT", s1, "0"], d)
        profile = pathlib.Path(d, "profile.txt").read_text(encoding="utf-8")
        board = pathlib.Path(d, "leaderboard.txt").read_text(encoding="utf-8")
        assert "games=2" in profile and "wins=2" in profile
        assert "total_score=290" in profile and "best_score=155" in profile
        assert board.count("|Tester") == 2
        assert board.index("155|") < board.index("135|")
        assert_ok("跨进程统计累计和排行榜持久化")

    with tempfile.TemporaryDirectory() as d:
        out = run(321, ["1", "9", "3", "6", "0"], d)
        assert "任务1：猜数字 (0-9)" in out
        assert "太大了！" in out and "太小了！" in out and "恭喜你，猜对了！" in out
        banner = "HEX GUESS - C 语言猜数字游戏（全功能版）"
        assert out.count(banner) == 2, out.count(banner)
        assert_ok("基础 0-9 模式调用及返回主菜单")

    with tempfile.TemporaryDirectory() as d:
        lines = [
            "9", "012", "345", "678", "9AB", "CDE", "F01", "234", "567",
        ] + ["0"] * 12
        out = run(777, lines, d)
        assert "任务2&3：猜三位十六进制数" in out
        assert "感谢游玩，再见！" in out
        assert_ok("基础十六进制模式调用及正常返回")

    with tempfile.TemporaryDirectory() as d:
        out = run(112, ["2", "foo", "3", "MENU", "0"], d)
        assert out.count("无效的难度选择") == 2
        assert "已取消难度选择，返回主菜单。" in out
        assert "感谢游玩，再见！" in out
        assert not pathlib.Path(d, "profile.txt").exists()
        assert_ok("难度选择非法输入重试与 MENU 取消")

    with tempfile.TemporaryDirectory() as d:
        s1 = next(secrets_for(4040))
        lines = ["2", "2", "HardLuck"] + wrong_guesses(s1, 5) + ["0"]
        out = run(4040, lines, d)
        assert "已选择：困难模式（5 次机会，不提供提示）。" in out
        assert "难度: 困难模式    目标：猜出 3 位且互不重复的十六进制密码，共 5 次有效机会。" in out
        assert "[第 5 次有效机会]" in out and "[第 6 次有效机会]" not in out
        assert "本局结果：挑战失败" in out and f"正确密码: {s1}" in out
        assert "有效机会: 5/5" in out and "最终得分: 0" in out
        profile = pathlib.Path(d, "profile.txt").read_text(encoding="utf-8")
        assert "games=1" in profile and "wins=0" in profile
        assert "total_score=0" in profile and "best_score=0" in profile
        assert not pathlib.Path(d, "leaderboard.txt").exists()
        assert_ok("困难模式 5 次机会上限、失败零分且不写排行榜")

    with tempfile.TemporaryDirectory() as d:
        s1 = next(secrets_for(5050))
        lines = ["2", "2", "HardWin", "HINT", "STATUS", "HELP", s1, "0"]
        out = run(5050, lines, d)
        assert "困难模式不提供提示，本次操作不消耗机会。" in out
        assert "已用机会: 0/5" in out and "提示: 当前为困难模式，不提供提示" in out
        assert "HINT（困难模式不可用）" in out
        assert "本局结果：破译成功" in out
        assert "最终综合分  : 140（段位：钻石）" in out
        board = pathlib.Path(d, "leaderboard.txt").read_text(encoding="utf-8")
        profile = pathlib.Path(d, "profile.txt").read_text(encoding="utf-8")
        assert "140|1|0|0|0|困难模式|HardWin" in board
        assert "games=1" in profile and "wins=1" in profile
        assert "best_score=140" in profile and "achievements=15" in profile
        assert_ok("困难模式提示不可用、不扣机会、一次猜中 140 分")

    with tempfile.TemporaryDirectory() as d:
        gen = secrets_for(6060)
        s1, s2 = next(gen), next(gen)
        out = run(6060, ["2", "1", "Restarter", "RESTART", s2, "0"], d)
        assert "已放弃当前进度，重新开始本局（本次尝试不计入统计）。" in out
        assert out.count("本局结果：破译成功") == 1
        assert "本局结果：挑战失败" not in out
        assert "最终综合分  : 155（段位：钻石）" in out
        board = pathlib.Path(d, "leaderboard.txt").read_text(encoding="utf-8")
        profile = pathlib.Path(d, "profile.txt").read_text(encoding="utf-8")
        assert board.count("|Restarter") == 1
        assert "155|1|0|0|0|简单模式|Restarter" in board
        assert "games=1" in profile and "wins=1" in profile
        assert "total_score=155" in profile and "best_score=155" in profile
        assert_ok("RESTART 立即重开且丢弃的进度不写入统计和排行榜")

    with tempfile.TemporaryDirectory() as d:
        gen = secrets_for(7070)
        s1, s2, s3 = next(gen), next(gen), next(gen)
        out = run(7070, ["3", "2", "HardHero", s1, s2, s3, "0"], d)
        assert "闯关成功：三关全部完成" in out
        assert "难度: 困难模式" in out and "累计得分: 420" in out
        board = pathlib.Path(d, "leaderboard.txt").read_text(encoding="utf-8")
        assert "420|3|0|0|0|闯关三关·困难|HardHero" in board
        assert_ok("困难模式闯关三关累计 420 分并记录难度")

    with tempfile.TemporaryDirectory() as d:
        gen = secrets_for(8080)
        s1, s2 = next(gen), next(gen)
        lines = ["4", "2", "Duelist", "Duelist", "Rival", s1, "", s2, "0"]
        out = run(8080, lines, d)
        assert "本场难度：困难模式" in out
        assert "双人对战结果" in out and "本场双人对战平局。" in out
        assert "1/5" in out and "1/8" not in out
        assert "对战冠军" not in out
        board = pathlib.Path(d, "leaderboard.txt").read_text(encoding="utf-8")
        profile = pathlib.Path(d, "profile.txt").read_text(encoding="utf-8")
        assert "140|1|0|0|0|双人对战·困难|Duelist" in board
        assert "140|1|0|0|0|双人对战·困难|Rival" in board
        assert "games=1" in profile and "wins=1" in profile
        assert "achievements=15" in profile
        assert_ok("困难模式双人对战双方各 5 次机会、平局与记录")

    with tempfile.TemporaryDirectory() as d:
        gen = secrets_for(8181)
        s1, s2 = next(gen), next(gen)
        lines = ["4", "1", "Host", "Alice", "Bob"] + wrong_guesses(s1, 8) + ["", s2, "0"]
        out = run(8181, lines, d)
        assert "玩家 1 回合已完成" in out
        player2_start = out.index("双人对战 - 玩家 2 回合")
        assert f"正确密码: {s1}" not in out[:player2_start]
        assert f"正确密码: {s1}" in out[player2_start:]
        assert f"正确密码: {s2}" in out
        assert "本场双人对战胜者：Bob" in out
        assert_ok("交接前不显示玩家 1 的结算密码")

    with tempfile.TemporaryDirectory() as d:
        gen = secrets_for(8282)
        s1, s2 = next(gen), next(gen)
        lines = ["4", "2", "Host", "Alice", "Bob"]
        lines += wrong_guesses(s1, 5) + [""] + wrong_guesses(s2, 5) + ["0"]
        out = run(8282, lines, d)
        assert "双方均未能破译，本场平局。" in out
        assert "本场双人对战胜者" not in out
        assert not pathlib.Path(d, "leaderboard.txt").exists()
        assert_ok("双人均未破译时按平局结算")

    print("ALL INTEGRATION CHECKS PASSED")


if __name__ == "__main__":
    main()
