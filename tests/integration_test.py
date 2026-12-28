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
        timeout=20,
    )
    output = completed.stdout.decode("utf-8", errors="replace")
    assert completed.returncode == 0, (completed.returncode, output)
    return output


def assert_ok(description):
    print("PASS", description)


def records(directory, filename="replays.txt"):
    lines = pathlib.Path(directory, filename).read_text(encoding="utf-8").splitlines()
    return [line.split("|") for line in lines]


def profile_fields(directory):
    lines = pathlib.Path(directory, "profile.txt").read_text(encoding="utf-8").splitlines()
    return dict(line.split("=", 1) for line in lines)


def quick_win_seconds(board, score, attempts, mode, name):
    # time(NULL) may advance by one second during piped input.
    matches = [row for row in (line.split("|") for line in board.splitlines())
               if row[:2] == [str(score), str(attempts)] and row[3:] == ["0", "0", mode, name]]
    assert len(matches) == 1, board
    seconds = int(matches[0][2])
    assert 0 <= seconds < 10, seconds
    return seconds


def test_scoreboards():
    modes = ["简单模式", "困难模式", "闯关三关·简单", "闯关三关·困难", "双人对战·简单", "双人对战·困难"]
    with tempfile.TemporaryDirectory() as d:
        board = pathlib.Path(d, "leaderboard.txt")
        old = [f"{i}|3|9|0|0|{modes[0]}|Old{i}" for i in range(70)]
        old += [f"{i}|3|9|0|0|{mode}|Test{i}" for mode in modes[1:] for i in range(1, 8)]
        old += ["120|1|3|0|0|旧标签|元老"]
        original = "\r\n".join(old).encode("utf-8")
        board.write_bytes(original)
        out = run(123, ["5", "0"], d)
        assert all(title in out for title in ("单局 · 简单", "三关 · 困难", "对战 · 简单", "历史成绩", "元老"))
        assert board.read_bytes() == original
        run(123, ["2", "1", "New", next(secrets_for(123)), "0"], d)
        rows = records(d, board.name)
        assert len(rows) == 31 and rows[-1][-2:] == ["旧标签", "元老"]
        for mode in modes:
            scores = [int(row[0]) for row in rows if row[5] == mode]
            assert scores == ([155, 69, 68, 67, 66] if mode == modes[0] else [7, 6, 5, 4, 3])
        assert_ok("完整扫描旧榜，六组各留前五，未知标签单列")

    with tempfile.TemporaryDirectory() as d:
        board = pathlib.Path(d, "leaderboard.txt")
        bad = "999|1|1|0|0|简单模式|Corrupt"
        rows = ["x" * 255 + bad, bad + "\x00", bad + "|extra", bad + "x" * 32,
                "100|2|8|0|0|简单模式|Slow", "100|2|1|0|0|简单模式|Fast",
                "100|1|9|0|0|简单模式|Fewer", "100|2|1|0|0|简单模式|Alpha"]
        board.write_bytes(("\n".join(rows) + "\n" + bad).encode("utf-8") + b"\xed\xa0\x80\n")
        out = run(123, ["5", "0"], d)
        assert "Corrupt" not in out and "\ufffd" not in out
        assert out.index("Fewer") < out.index("Alpha") < out.index("Fast") < out.index("Slow")
        assert_ok("跳过损坏及超长榜单行，同分按机会、时间和名称排序")

    with tempfile.TemporaryDirectory() as d:
        run(123, ["2", "1", "Host", next(secrets_for(123)), "0"], d)
        old = {p: p.read_bytes() for p in pathlib.Path(d).glob("*.txt")}
        for path in old:
            path.with_suffix(".txt.tmp").mkdir()
        out = run(456, ["2", "1", next(secrets_for(456)), "0"], d)
        assert "无法写入排行榜文件" in out and "无法写入回放文件" in out
        assert "无法写入个人统计文件" in out
        assert all(path.read_bytes() == content for path, content in old.items())
        assert_ok("临时文件写入失败时保留已有档案、榜单和回放")

    with tempfile.TemporaryDirectory() as d:
        nested = pathlib.Path(d, "我的存档🎲")
        nested.mkdir()
        run(123, ["2", "1", "小林", next(secrets_for(123)), "0"], d, env_dir=nested)
        out = run(123, ["5", "R", "1", "0", "0"], d, env_dir=str(nested) + os.sep)
        assert "小林" in out and "得分 155" in out and profile_fields(nested)["games"] == "1"
        assert not list(nested.glob("*.tmp")) and not list(pathlib.Path(d).glob("*.txt"))
        out = run(123, ["2", "1", "长路径", next(secrets_for(123)), "0"], d, env_dir="x" * 600)
        assert "无法写入个人统计文件" in out and "无法读取回放文件" in out
        assert not list(pathlib.Path(d).glob("*.txt"))
        assert_ok("中文和表情路径兼容，过长路径不截断也不回落到默认目录")


def test_replays():
    with tempfile.TemporaryDirectory() as d:
        out = run(29450, ["r", "0"], d)
        assert "暂无回放" in out and not list(pathlib.Path(d).iterdir())
        run(29450, ["2", "1", " 测|试 ", "AB", "AAA", "STATUS", "HINT", "125", "125", "1f2", "0"], d)
        row, = records(d)
        assert row[0] == "R2" and row[2:7] == ["0", "1", "0", "测试", "1F2"] and row[8] == "4"
        assert [step.split(":")[1] for step in row[9:]] == ["H1", "125", "125", "1F2"]
        times = [int(step.split(":")[0]) for step in row[9:]]
        assert times == sorted(times) and 0 <= times[0] <= times[-1] <= int(row[7])
        before = {p: (p.read_bytes(), p.stat().st_mtime_ns) for p in pathlib.Path(d).glob("*.txt")}
        out = run(29450, ["REPLAY", "x", "2", "1", "", "", "p", "", "", "B", "0", "5", "0"], d)
        assert out.count("无效的回放编号") == 2 and "第 1 位是 1" in out
        assert out.count("第 2/4 步") == 2 and out.count("125   +o-   重复") == 2
        assert "1F2" not in out.split("第 4/4 步")[0] and "答案 1F2  得分 102" in out
        run(29450, ["r", "1"], d)  # EOF while browsing must not rewrite a profile.
        assert before == {p: (p.read_bytes(), p.stat().st_mtime_ns) for p in pathlib.Path(d).glob("*.txt")}
        assert_ok("空回放、中文名称、提示与重复、前进回退和只读浏览")

    with tempfile.TemporaryDirectory() as d:
        gen = secrets_for(130)
        a, b, c = next(gen), next(gen), next(gen)
        wrong = wrong_guesses(a, 1)[0]
        run(130, ["2", "1", "Tester", wrong, "RESTART", "HINT", b, "2", "1",
                  wrong_guesses(c, 1)[0], "MENU", "0"], d)
        row, = records(d)
        assert row[6] == b and row[8] == "2" and row[9].endswith(":H1")
        assert profile_fields(d)["games"] == "1"
        assert_ok("重开丢弃旧步骤，中止不记录回放")

    with tempfile.TemporaryDirectory() as d:
        gen = secrets_for(305)
        a, b, c, e = [next(gen) for _ in range(4)]
        out = run(305, ["3", "2", "Runner", "HINT", *wrong_guesses(a, 5), "Y", b, c, e,
                         "r", "4", "", "", "", "", "0", "0"], d)
        rows = records(d)
        assert [r[2:5] for r in rows] == [["1", str(i), "1"] for i in (3, 2, 1, 1)]
        assert [r[6] for r in rows] == [e, c, b, a]
        assert rows[-1][8] == "5" and all(":H" not in op for op in rows[-1][9:])
        assert f"回放结束  答案 {a}  得分 0" in out and "第 5/5 步" in out
        assert records(d, "leaderboard.txt")[0][:2] == ["420", "8"]
        assert_ok("困难闯关保存失败和复活两次回合，计入总机会")

    with tempfile.TemporaryDirectory() as d:
        secrets = list(itertools.islice(secrets_for(995), 23))
        assert len(secrets) == 23
        lines = ["2", "1", "History", secrets[0]]
        for secret in secrets[1:]:
            lines += ["2", "1", secret]
        run(995, lines + ["0"], d)
        rows = records(d)
        assert [r[6] for r in rows] == secrets[-20:][::-1] and len(rows) == 20
        out = run(995, ["r", "21", "20", "", "0", "0"], d)
        assert "无效的回放编号" in out and f"答案 {secrets[3]}" in out
        assert_ok("跨进程读取最近 20 个回合，按完成顺序淘汰最旧记录")

    with tempfile.TemporaryDirectory() as d:
        path = pathlib.Path(d, "replays.txt")
        prefix = "R1|2024-02-29 23:59|0|1|0|Valid|1F2|21|"
        good = prefix + "3|0:H|9:125|21:1F2"
        invalid = [prefix + steps for steps in (
            "1|0:125", "2|1:1F2|2:125", "2|18:H|17:1F2", "1|22:1F2", "0", "1|0:112",
            "1|0:Z12", "2|0:H", "1|0:1F2|1:125", "4|0:H|1:H|2:H|3:1F2", "1|x:1F2",
            "9" + "|1:125" * 9, "999999999|1:1F2", "1|1:1F2|", "1|0:+12")]
        invalid += [good.replace(old, new) for old, new in (
            ("R1", "R2"), ("2024", "2023"), ("23:59", "24:00"), ("|1F2|", "|111|"),
            ("|0|1|0|", "|0|1|1|"), ("|0|1|0|", "|7|1|0|"), ("|0|1|0|", "|1|4|0|"),
            ("|0|1|0|", "|2|2|0|"), ("Valid", ""), ("Valid", "x" * 32), ("Valid", "A\x1bB"))]
        invalid += [prefix.replace("R1", "R2") + steps for steps in (
            "2|0:H0|1:1F2", "2|0:H4|1:1F2", "2|0:H12|1:1F2", "3|0:H1|1:H1|2:1F2")]
        invalid += [prefix + "2|0:H1|1:1F2"]  # R1 的提示不带位置编号。
        invalid += ["x" * 255 + good, good + "\x00"]
        body = "\n".join(invalid).replace("Valid", "Invalid").encode("utf-8")
        body += b"\r\n" + good.replace("Valid", "Invalid").encode("utf-8").replace(b"Invalid", b"\xffInvalid")
        path.write_bytes(body + b"\r\n" + good.encode("utf-8"))
        out = run(123, ["R", "1", "", "", "0", "0"], d)
        assert "Invalid" not in out and out.count("Valid") == 1 and "第 2/3 步  9 秒" in out
        assert "答案 1F2  得分 118  用时 21 秒" in out
        run(123, ["2", "1", "Fresh", next(secrets_for(123)), "0"], d)
        assert [row[5] for row in records(d)] == ["Fresh", "Valid"]
        assert_ok("回放过滤损坏行、非法日期、超限操作、时间倒退和未完局")

    with tempfile.TemporaryDirectory() as d:
        path = pathlib.Path(d, "replays.txt")
        old = "R1|2026-12-14 12:00|0|1|0|Old|1F2|3|3|1:125|2:H|3:1F2"
        path.write_text(old + "\n", encoding="utf-8")
        out = run(29450, ["2", "1", "New", "1FA", "HINT", "HINT", "1F2", "0"], d)
        assert "第 3 位密码是 '2'" in out and "三位均已知" in out
        new, converted = records(d)
        assert new[8] == "3" and new[10].endswith(":H3")
        assert converted[10] == "2:H1" and converted[0] == "R2"
        out = run(0, ["R", "2", "", "", "B", "1", "", "", "B", "0", "0"], d)
        assert "第 1 位是 1" in out and "第 3 位是 2" in out
        assert_ok("跳过已猜对位置、三位已知不扣机会、旧回放转存后仍显示原提示")


def duel_lines(seed, winners, owner="Alice", hard=False):
    """按每局胜者构造双方输入。平局使用双方失败，避免依赖机器计时。"""
    lines = ["series", "2" if hard else "1", owner, "Alice", "Bob"]
    gen = secrets_for(seed)
    played = []
    for index, winner in enumerate(winners):
        if index:
            lines.append("")  # 开始下一局
        for turn in range(2):
            player = (index + turn) % 2 + 1
            secret = next(gen)
            if turn:
                lines.append("")  # 完成交接
            if not winner:
                lines.extend(wrong_guesses(secret, 5 if hard else 8))
            else:
                if player != winner:
                    lines.extend(wrong_guesses(secret, 1))
                lines.append(secret)
            played.append((str(index + 1), ("Alice", "Bob")[player - 1], secret))
    return lines, played


def test_series():
    with tempfile.TemporaryDirectory() as d:
        lines, played = duel_lines(104, [1, 1])
        out = run(104, lines + ["0"], d)
        assert out.count("双人对战结果") == 2 and "系列赛冠军：Alice" in out
        assert "第 2 局 · 玩家 2 先手 · 比分 1 : 0" in out
        assert "系列赛比分  Alice 2 : 0 Bob" in out
        assert out.count("对战冠军") == 1 and out.index("对战冠军") > out.index("第 2 局")
        rows = records(d)
        assert all(row[2] == "3" for row in rows)
        assert [(r[3], r[5], r[6]) for r in rows] == played[::-1]
        assert profile_fields(d)["games"] == "2" and int(profile_fields(d)["achievements"]) & 32
        assert_ok("三局两胜 2 比 0，次局换先手，回放按实际出手顺序保存")

    with tempfile.TemporaryDirectory() as d:
        lines, played = duel_lines(229, [2, 1, 2], owner="Bob", hard=True)
        lines[0] = "S"
        out = run(229, lines + ["0"], d)
        assert "第 3 局 · 玩家 1 先手 · 比分 1 : 1" in out and "系列赛冠军：Bob" in out
        assert "系列赛比分  Alice 1 : 2 Bob" in out and out.count("对战冠军") == 1
        assert [(r[3], r[5], r[6]) for r in records(d)] == played[::-1]
        board = records(d, "leaderboard.txt")
        assert len(board) == 5 and all(row[5] == "双人对战·困难" for row in board)
        profile = profile_fields(d)
        assert profile["games"] == profile["wins"] == "3" and profile["total_score"] == "405"
        assert int(profile["achievements"]) & 32
        assert_ok("困难系列赛决胜局，玩家 2 夺冠，按本人回合更新档案")

    with tempfile.TemporaryDirectory() as d:
        lines, played = duel_lines(611, [1, 0, 2, 2])
        out = run(611, lines + ["0"], d)
        assert "本局平局，不计胜场" in out and "第 3 局 · 玩家 1 先手 · 比分 1 : 0" in out
        assert "第 4 局 · 玩家 2 先手 · 比分 1 : 1" in out and "系列赛冠军：Bob" in out
        assert [(r[3], r[5], r[6]) for r in records(d)] == played[::-1]
        profile = profile_fields(d)
        assert profile["games"] == "4" and profile["wins"] == "3"
        assert not (int(profile["achievements"]) & 32)
        assert_ok("平局加赛到第四局，单局胜者未获得整场冠军成就")

    with tempfile.TemporaryDirectory() as d:
        gen = secrets_for(717)
        a, _, c = next(gen), next(gen), next(gen)
        run(717, ["S", "1", "Alice", "Alice", "Bob", a, "MENU", "0"], d)
        run(717, ["4", "1", "Alice", "Bob", a, "", "MENU", "0"], d)
        assert not pathlib.Path(d, "replays.txt").exists()
        assert not pathlib.Path(d, "leaderboard.txt").exists() and profile_fields(d)["games"] == "0"
        out = run(717, ["S", "1", "Alice", "Bob", a, "", "RESTART", *wrong_guesses(c, 1), c,
                        "", next(gen), "MENU", "0"], d)
        assert "第 2 局" in out and "本局未保存" in out and "系列赛冠军：" not in out
        assert [row[6] for row in records(d)] == [c, a]
        assert len(records(d, "leaderboard.txt")) == 2 and profile_fields(d)["games"] == "1"
        assert not (int(profile_fields(d)["achievements"]) & 32)
        assert_ok("交接和后手可中止，重开只留最终回合，已完成局继续保留")

    with tempfile.TemporaryDirectory() as d:
        lines, played = duel_lines(188, [1], owner="Host")
        out = run(188, lines + ["MENU", "0"], d)
        assert "保留已完成的对局" in out and "系列赛冠军：" not in out
        assert [r[6] for r in records(d)] == [turn[2] for turn in played[::-1]]
        assert profile_fields(d)["games"] == "0"
        assert_ok("局间主动结束不产生冠军，不影响旁观者的个人档案")


def test_arcade():
    with tempfile.TemporaryDirectory() as d:
        out = run(29450, ["L", "123", "3bf", "hint", "a3f", "0"], d)
        assert "不消耗机会" in out and "3BF  o-+" in out and "教学完成" in out
        assert not list(pathlib.Path(d).iterdir())
        assert_ok("教学错误重试、三种反馈和零写入")

    with tempfile.TemporaryDirectory() as d:
        run(29450, ["2", "1", "Ana", "125", "HINT", "125", "SAVE", "0"], d)
        path = pathlib.Path(d, "save-solo.txt")
        assert profile_fields(d)["games"] == "0"
        original = path.read_bytes()
        header, progress = original.splitlines()
        assert header.startswith(b"S1|") and progress.startswith(b"R2|")
        invalid = [original[:20], original.replace(b"|Ana|", b"|Bob|"), original + b"extra"]
        for version, draft in ((b"S1", b"1_2"), (b"S2", b"1_"), (b"S2", b"G_2"),
                               (b"S2", b"1_2_"), (b"S3", b"1_2")):
            invalid.append(version + header[2:] + draft + b"\n" + progress + b"\n")
        for bad in invalid:
            path.write_bytes(bad)
            assert "存档损坏" in run(0, ["C", "0"], d)
            assert path.read_bytes() == bad
        assert_ok("拒绝残缺、串档、非法草稿和多余内容，保留原文件")
        path.write_bytes(original)
        run(1, ["C", "2", "1F2", "0"], d)
        assert not path.exists()
        assert records(d, "leaderboard.txt")[0][:2] == ["102", "4"]
        assert [x.split(":")[1] for x in records(d)[0][9:]] == ["125", "H2", "125", "1F2"]
        assert_ok("跨进程续玩还原重复猜测与提示扣分，只结算一次")

    with tempfile.TemporaryDirectory() as d:
        run(29450, ["3", "1", "Ana", "1F2", *wrong_guesses("F80"), "Y", "HINT", "SAVE", "0"], d)
        out = run(77, ["C", "3", "10A", next(secrets_for(77)), "0"], d)
        assert "第 2 关，累计 155 分，剩余复活币 0 枚" in out
        row, = records(d, "leaderboard.txt")
        assert row[:2] == ["445", "12"] and row[3:] == ["1", "0", "闯关三关·简单", "Ana"], row
        assert profile_fields(d)["games"] == "4" and not pathlib.Path(d, "save-route.txt").exists()
        assert_ok("三关读档保留已使用的复活币、关卡、累计分和机会")

    with tempfile.TemporaryDirectory() as d:
        run(9, ["D", "Ana", "HINT", "MENU", "0"], d)
        state = records(d, "save-daily.txt")[1]
        answer = state[6]
        out = run(17, ["D", "RESTART", answer, "0"], d)
        assert "不能重开" in out and not pathlib.Path(d, "save-daily.txt").exists()
        fields = profile_fields(d)
        assert fields["daily_date"] == state[3] and fields["daily_streak"] == "1"
        assert fields["daily_score"] == "135" and records(d)[0][8] == "2"
        before = {p: p.read_bytes() for p in pathlib.Path(d).iterdir()}
        assert "练习局" in run(5, ["D", answer, "0"], d)
        assert before == {p: p.read_bytes() for p in pathlib.Path(d).iterdir()}
        assert_ok("每日题跨种子恢复、禁止重开、再练不改首分和回放")
        out = run(18, ["P", "2", "ana", "P", "2", "Bee", "D", *wrong_guesses(answer), "0"], d)
        assert "已有同名玩家" in out and profile_fields(d) == fields
        second = pathlib.Path(d, "player2-profile.txt").read_text(encoding="utf-8")
        assert "daily_won=0" in second and "daily_streak=1" in second
        assert records(d)[0][5:7] == ["Bee", answer]
        assert_ok("玩家独立、昵称去重、同日同题、失败计入连续天数")

    with tempfile.TemporaryDirectory() as d:
        out = run(29450, ["T", "Ana", "", "1F2", "F80", *wrong_guesses("10A"), "7F9", "END", "0"], d)
        assert "破译 3/4 局  最长连胜 2 局  奖励 10 分  总分 475" in out
        assert records(d, "leaderboard.txt") == [["475", "11", "60", "0", "0", "限时60秒", "Ana"]]
        assert len(records(d)) == 4 and profile_fields(d)["sprint_best"] == "475"
        assert profile_fields(d)["total_score"] == "465"
        assert_ok("限时榜单独计奖励，连胜中断后从零开始")
        before = {p: p.read_bytes() for p in pathlib.Path(d).iterdir()}
        run(29450, ["P", "G", "2", "1", "1F2", "T", "", "F80", "END", "0"], d)
        assert before == {p: p.read_bytes() for p in pathlib.Path(d).iterdir()}
        assert_ok("访客单局和限时不写入任何文件")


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
        quick_win_seconds(board, 155, 1, "简单模式", "Tester")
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
        lines = ["4", "1", "Alice", "", "Bob", s1, ""] + wrong_guesses(s2) + ["0"]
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
        quick_win_seconds(board, 140, 1, "困难模式", "HardWin")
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
        quick_win_seconds(board, 155, 1, "简单模式", "Restarter")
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
        quick_win_seconds(board, 420, 3, "闯关三关·困难", "HardHero")
        assert_ok("困难模式闯关三关累计 420 分并记录难度")

    with tempfile.TemporaryDirectory() as d:
        gen = secrets_for(8080)
        s1, s2 = next(gen), next(gen)
        lines = ["4", "2", "Duelist", "Duelist", "Rival", s1, "", s2, "0"]
        out = run(8080, lines, d)
        assert "本场难度：困难模式" in out
        assert "双人对战结果" in out
        assert "1/5" in out and "1/8" not in out
        board = pathlib.Path(d, "leaderboard.txt").read_text(encoding="utf-8")
        profile = pathlib.Path(d, "profile.txt").read_text(encoding="utf-8")
        t1 = quick_win_seconds(board, 140, 1, "双人对战·困难", "Duelist")
        t2 = quick_win_seconds(board, 140, 1, "双人对战·困难", "Rival")
        if t1 == t2:
            assert "本场双人对战平局。" in out
        else:
            assert "本场双人对战胜者：" + ("Duelist" if t1 < t2 else "Rival") in out
        assert "games=1" in profile and "wins=1" in profile
        assert ("对战冠军" in out) == (t1 < t2)
        assert int(profile_fields(d)["achievements"]) == (47 if t1 < t2 else 15)
        assert_ok("困难模式双人对战双方各 5 次机会，按实际用时判平局或胜负")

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
        lines = ["4", "2", "玩家2", "", ""]
        lines += wrong_guesses(s1, 5) + [""] + wrong_guesses(s2, 5) + ["0"]
        out = run(8282, lines, d)
        assert "双方均未能破译，本场平局。" in out
        assert "本场双人对战胜者" not in out
        assert [row[5] for row in records(d)] == ["访客", "玩家2"]
        assert profile_fields(d)["games"] == "1"
        assert not pathlib.Path(d, "leaderboard.txt").exists()
        assert_ok("双人均未破译时按平局结算")

    test_scoreboards()
    test_replays()
    test_series()
    test_arcade()
    print("ALL INTEGRATION CHECKS PASSED")


if __name__ == "__main__":
    main()
