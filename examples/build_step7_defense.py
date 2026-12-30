"""Rebuild the Step 7 oral defense from frozen Step 6 logs and the Step 5.2 probe."""
import argparse
import re
from io import BytesIO
from pathlib import Path
from xml.etree import ElementTree
from zipfile import ZipFile

from summarize_step6 import ROOT, aggregate, load, read, require, verify

NOTES = ROOT.parents[1] / "docs/step7/defense/README.md"
CASE = "C_p3_heavy_tail_3"
MODES = ("ordered", "lower", "capacity", "slot")
NAVY, GREEN, HOT, GRAY = "102E43", "006F68", "B6411C", "486274"
PALE, INK, MINT, WHITE = "DFE9EA", "152F44", "74E4CD", "FFFFFF"


def evidence():
    data = load()
    verify(data)
    tables = aggregate(data)

    def one(table, group, **filters):
        row, = [r for r in tables[table] if r["group"] == group and
                all(r[k] == v for k, v in filters.items())]
        return row

    timing = {(p, m): one("timing", "primary", baseline="full", platform=p, mode=m)
              for p in ("msvc", "gcc") for m in MODES}
    main = timing["msvc", "slot"]
    require([timing["msvc", m]["trials"] for m in MODES] == [246848, 70675, 52355, 52232]
            and main["n"] == 800 and main["feasible"] == 246848, "changed pruning data")
    for p, bad, ratio in (("msvc", 20, 1.327), ("gcc", 49, 1.213)):
        row = timing[p, "slot"]
        require((row["worse"], round(row["median_ratio"], 3)) == (bad, ratio)
                and one("timing", "C", platform=p, baseline="full", mode="slot")["worse"] == 80,
                "timing claims need revision")

    rev = one("prefixes", "primary")["reversed_cases"]
    a, b, c = (one("triggers", group, mode="joint") for group in "ABC")
    require(rev == 473 and a["triggered"] == b["triggered"] == 0 and
            (a["tasks"], a["eligibility"], a["hops"], a["idle"], a["multiple"], a["join"]) ==
            (22560, 21472, 941, 36, 91, 20) and b["tasks"] == b["eligibility"] == 11200,
            "joint trigger funnel changed")
    results = one("contrasts", "C", baseline="x_only", mode="joint")
    require((c["triggered"], c["moved"], results["better"], results["equal"], results["worse"]) ==
            (61, 12, 8, 68, 4), "stress outcomes changed")
    delta = sum(float(data["runs"][i, "joint"]["makespan_s"]) -
                float(data["runs"][i, "x_only"]["makespan_s"])
                for i in data["cases"] if i.startswith("C_"))
    require(delta == 24.5, "stress total changed")

    gap, = [r for r in read(ROOT.parent / "step52/proofs.csv")
            if r["case"] == "gap" and r["action"] == "slot"]
    require([round(float(gap[k]), 6) for k in ("U_s", "deadline_s", "begin_s", "end_s",
             "demand_lower_s", "free_upper_s", "full_eft_s")] == [10, 5, 2, 5, 6, 3, 12],
            "gap proof changed")
    pair = data["pairs"][CASE, "6"]
    require([float(pair[k]) for k in ("keep_q", "local_q", "keep_s", "local_s")] ==
            [106.25, 102, 106.25, 126], "projection or replay changed")
    events = {(r["mode"], r["task"]): (int(r["resource"]), float(r["start"]), float(r["end"]))
              for r in read(ROOT / "holdout/events.csv") if r["case"] == CASE and r["type"] == "task"}
    require([events[m, str(t)] for m in ("full", "joint") for t in (5, 6, 7)] ==
            [(1, 69, 106.25), (2, 58, 75.5), (0, 32, 56), (1, 43, 80.25), (0, 32, 102),
             (0, 102, 126)], "counterexample timeline changed")
    notes = re.findall(r"^### \d\d[^\n]+\n\n([^\n]+)", NOTES.read_text(encoding="utf-8"), re.M)
    require(len(notes) == 11, "expected one script for each slide")
    return notes, timing, rev, c, results, events


def rgb(code):
    return int.from_bytes(bytes.fromhex(code), "little")


class Deck:
    """One 16:9 slide per page. Everything is native text or an editable chart mark."""

    def __init__(self, presentation, notes):
        self.p = presentation
        self.p.PageSetup.SlideWidth = 960
        self.p.PageSetup.SlideHeight = 540
        self.notes = notes
        self.i = 0

    def bar(self, x, y, w, h, color):
        shape = self.slide.Shapes.AddShape(1, x, y, w, h)
        shape.Line.Visible = 0
        shape.Fill.Solid()
        shape.Fill.ForeColor.RGB = rgb(color)

    def text(self, x, y, value, size=18, color=INK, bold=False, width=860, align=1):
        shape = self.slide.Shapes.AddTextbox(1, x, y, min(width, 932 - x), size * 1.5)
        frame = shape.TextFrame
        frame.AutoSize = 0
        frame.WordWrap = 0
        frame.MarginLeft = frame.MarginRight = frame.MarginTop = frame.MarginBottom = 0
        frame.VerticalAnchor = 3
        tr = frame.TextRange
        tr.Text = str(value)
        tr.ParagraphFormat.Alignment = align
        font = tr.Font
        font.Name = "Arial"
        font.NameFarEast = "Microsoft YaHei"
        font.Size = size
        font.Bold = -1 if bold else 0
        font.Color.RGB = rgb(color)
        require(tr.BoundLeft >= 0 and tr.BoundLeft + tr.BoundWidth <= 945 and
                tr.BoundTop + tr.BoundHeight < 540, f"slide {self.i} text out of bounds: {value}")

    def page(self, section, heading, source="", dark=False):
        self.i += 1
        self.slide = self.p.Slides.Add(self.i, 12)
        self.slide.NotesPage.Shapes.Placeholders(2).TextFrame.TextRange.Text = self.notes[self.i - 1]
        self.slide.FollowMasterBackground = 0
        self.slide.Background.Fill.Solid()
        self.slide.Background.Fill.ForeColor.RGB = rgb(NAVY if dark else WHITE)
        shade = MINT if dark else GREEN
        self.text(48, 24, section, 14, shade, True)
        self.text(800, 24, f"HCDS    /    {self.i:02}", 13, shade, True, 110, 3)
        if heading:
            self.text(46, 59, heading, 29, WHITE if dark else NAVY, True)
        if source:
            self.bar(48, 485, 860, 1, "396174" if dark else PALE)
            self.text(48, 496, source, 12, "B2D3D7" if dark else GRAY)

    def rows(self, rows, y=136, dy=104):
        for i, (title, body) in enumerate(rows):
            top = y + dy * i
            self.text(48, top, f"0{i + 1}", 24, GREEN, True)
            self.text(115, top, title, 21, NAVY, True)
            self.text(115, top + 39, body, 17, GRAY)
            if i < len(rows) - 1:
                self.bar(48, top + dy - 14, 860, 1, PALE)


def compose(deck, timing, reverse, c, results, events):
    page, t, bar = deck.page, deck.text, deck.bar
    page("本科毕业设计   /   计算机专业复试", "", dark=True)
    t(44, 104, "异构集群 DAG 调度中的", 40, WHITE, True)
    t(44, 172, "多级安全剪枝", 49, MINT, True)
    t(48, 278, "如何减少通信试排，同时保持每一步调度决策不变？", 22, WHITE)
    t(48, 408, "SP-TCA-HEFT", 19, MINT, True)
    t(48, 450, "单工作流离散事件模拟    /    独立留出验证", 16, "C3DCDE")

    page("研究问题", "调度器耗时与工作流工期要分开衡量",
         "模型范围    单个有向无环图（DAG）  /  固定路径  /  逐跳存储转发  /  不可抢占")
    deck.rows([
        ("宿主机调度耗时 T   ·   微秒", "Full TCA-HEFT 在各可行处理器上试排输入传输和计算，比较最早完成时间。"),
        ("调度器只交付映射与槽序", "每个处理器有一个串行计算槽。模拟器在空链路日历上按实际申请顺序重新排队。"),
        ("模拟工作流工期 M   ·   秒", "最后一个任务的实际模拟完成时刻决定工期。规划时的链路预约不约束重放。"),
    ])
    t(48, 447, "剪枝希望降低 T，同时保持每一步选择以及 M 不变。", 17, GREEN, True)

    page("方法   /   SP-TCA-HEFT", "候选处理器要追平当前最优时间 U，须过三关",
         "U 来自已完成的真实试排。按下界访问候选，最终仍按（最早完成时间 EFT，处理器编号）选优。")
    deck.rows([
        ("无排队下界 L", "沿固定路径只加服务时间，再找最早可用计算空隙。即使这样也晚于 U，才可排除。"),
        ("链路可用时间", "计算耗时为 w，最晚开算时间为 U − w。沿路径倒推各跳截止时间，扣除已有预约。"),
        ("计算空隙", "若从最晚开算点起放不下连续的 w 秒，向前找能容纳计算的空隙，再检查链路容量。")
    ])
    t(48, 446, "同一有向链路独占。窗内总需求超过空闲时长，候选就不可能追平。", 17, GREEN, True)

    page("手算验证   /   开发探针 gap", "计算槽被占用，链路的可用时间从 6 秒缩至 3 秒",
         "数据    examples/step52/proofs.csv    /    gap，处理器 P5    /    图中展示实数边界")
    t(48, 119, "目标 U = 10 秒，计算需 2 秒。三份输入从第 2 秒起共需 6 秒链路服务。", 18, GRAY)
    x = 224
    for n in (0, 2, 5, 7, 8, 10, 12):
        left = x + n * 54
        bar(left, 197, 1, 176, PALE)
        t(left - 20, 164, n, 15, GRAY, False, 40, 2)
    t(888, 164, "秒", 15, GRAY)
    for i, (name, a, b, label, color) in enumerate([
            ("原链路窗口", 2, 8, "6 秒，刚好够用", GREEN),
            ("P5 计算槽", 7, 10, "已占用", NAVY),
            ("收紧后窗口", 2, 5, "仅余 3 秒", HOT)]):
        y = 205 + i * 60
        t(48, y + 4, name, 17, NAVY, True)
        bar(x + 54 * a, y, 54 * (b - a), 36, color)
        t(x + 54 * a, y + 5, label, 16, WHITE, True, 54 * (b - a), 2)
    t(48, 406, "最晚必须在第 5 秒开算。容量不足，可安全排除 P5。", 20, HOT, True)
    t(48, 445, "回查原 Full 的实际试排，P5 的最早完成时间为 12 秒。", 16, GRAY)

    page("正确性", "排除严格落后的候选，保留所有可能打平的位置",
         "证明依赖固定路由、单槽计算、独占链路与原比较键。改变模型或换成联合评分后须重新证明。")
    deck.rows([
        ("反证必要条件", "若能追平 U，各跳都必须落在各自时间窗内。同链路服务不能重叠，需求就不能超出容量。"),
        ("逐步归纳", "从同一前缀独立试排，平局仍由较小编号胜出。每步提交相同，最终映射、预约和重放一致。"),
        ("为浮点误差留出余量", "一级要求 L 大于 U 的下一个可表示值。需求向下估，容量向上估，不确定就恢复完整试排。")
    ])
    t(48, 448, "边界例   两个位置均在第 10 秒完成。若先试 P5 就剪掉 P4，会选错赢家。", 16, GREEN, True)

    page("实验设计   /   冻结版本 c05ce1f", "800 张正式留出图检验效果，80 张压力图另计",
         "同一台 i9-14900HX    /    Windows MSVC 19.44 与 WSL GCC 15.2    /    C++17 Release")
    for i, (n, name, label) in enumerate([
            (480, "A    通用异构", "目标通信计算比（CCR）为 0.1、1、5、10"),
            (320, "B    高 CCR 同步", "8 个逻辑参与者，模拟单级或两级同步"),
            (80, "C    机制压力", "刻意构造共享端点，不并入正式结果")]):
        y = 122 + i * 65
        t(48, y, n, 27, HOT if i == 2 else GREEN, True)
        t(151, y + 7, name, 18, NAVY, True)
        t(392, y + 7, label, 17, GRAY)
    bar(48, 330, 860, 1, PALE)
    t(48, 350, "每个变体逐位置回查 Full，主组 3,200 对计划、链路预约与重放全部一致。", 18, GREEN, True)
    t(48, 400, "同一输入上每种静态策略交错计时 5 次，先取各自中位数。", 17)
    t(48, 435, "逐图计算 T(Full) / T(变体)，再取 800 张图的中位数。比值大于 1 表示调度更快。", 17)

    row = timing["msvc", "slot"]
    page("消融实验   /   A + B", f"完整试排减少 {row['reduction']:.2%}，主要收益来自第一级",
         "数据    holdout/runs.csv、timings.csv、timings_gcc.csv    /    宿主机计时含排序、筛选和试排")
    for x, label in ((48, "逐级启用"), (222, "完整试排次数"), (654, "MSVC 耗时比"), (794, "GCC 耗时比")):
        t(x, 129, label, 15, GRAY, True)
    for i, (name, m) in enumerate(zip(("Full", "仅排序", "加无排队下界", "加链路容量", "加计算空隙"),
                                        ("full", *MODES))):
        y = 170 + i * 43
        count = row["feasible"] if i == 0 else timing["msvc", m]["trials"]
        t(48, y, name, 17, NAVY, i == 4)
        length = count / row["feasible"] * 302
        bar(222, y + 5, length, 16, GREEN if i > 1 else "92AAB4")
        t(232 + length, y, f"{count:,}", 16, NAVY, True)
        for x, platform in ((670, "msvc"), (801, "gcc")):
            ratio = 1 if i == 0 else timing[platform, m]["median_ratio"]
            t(x, y, f"{ratio:.3f}×", 17, HOT if ratio < 1 else GREEN if ratio > 1 else GRAY, True)
    bar(48, 386, 860, 1, PALE)
    t(48, 401, "第三级额外排除 123 次。模拟工期保持不变。", 18, GREEN, True)
    t(48, 439, "主组仍有 20 例（MSVC）和 49 例（GCC）变慢。C 组 80 例在两套环境下全部变慢。", 16)

    page("另一项假设   /   改放竞争任务 X", f"{reverse} 张图出现链路顺序反转，联合评分却一次也没触发",
         "数据    holdout/controls.csv、diagnostics.csv    /    反转按图统计，筛选按任务统计")
    t(48, 122, "尝试将 X 移到生产者处，减少汇合任务 J 的等待。触发前，先检查结构和竞争关系。", 17, GRAY)
    t(48, 182, "A    通用异构", 19, NAVY, True)
    funnel = [("全部任务", 22560), ("单输入出口", 1088), ("满足单跳条件", 147),
              ("恰有一个竞争者", 20), ("对端是汇合出口", 0)]
    for i, (label, n) in enumerate(funnel):
        x = 48 + 178 * i
        t(x, 221, f"{n:,}", 26, HOT if i == 4 else GREEN, True)
        t(x, 270, label, 15, GRAY)
        if i != 4:
            t(x + 125, 221, "→", 22, GRAY)
    bar(48, 320, 860, 1, PALE)
    t(48, 340, "B    高 CCR 同步", 19, NAVY, True)
    t(48, 381, "中间归并还要广播，最终出口又有多个输入。11,200 个任务全部不满足第一项条件。", 17)
    t(48, 437, "主组 800 张图的工期全部持平。没有可比决策，无法判断哪种评分更好。", 18, HOT, True)

    page("机制压力测试   /   C 组单列", "联合评分采纳了 12 次改放，其中 4 次拖慢整图",
         "数据    holdout/pairs.csv、runs.csv    /    C 组刻意构造竞争，不能用来估计通用负载的触发概率")
    t(48, 125, "按预计申请顺序重算输入。仅当以下联合值严格下降时，才把 X 移到生产者所在位置。", 17, GRAY)
    t(48, 175, "Q = max（X 完成时间，J 完成时间，其他已排任务的最晚完成时间）", 20, GREEN, True)
    t(48, 245, f"{c['n']} 张压力图中有 {c['triggered']} 次触发。按整图工期与只看 X 的方案比较，未触发的输入也计入。", 17)
    x = 48
    for k, label, color in (("better", "改善", GREEN), ("equal", "持平", "B8C9CE"), ("worse", "退化", HOT)):
        w = 860 * results[k] / results["n"]
        bar(x, 296, w, 28, color)
        x += w
    t(48, 335, "8 例改善", 18, GREEN, True)
    t(385, 335, "68 例持平", 18, GRAY, True, 190, 2)
    t(720, 335, "4 例退化", 18, HOT, True, 188, 3)
    t(48, 418, "逐图工期差的中位数为 0 秒，合计反而增加 24.5 秒。", 22, HOT, True)

    page("最差退化   /   C_p3_heavy_tail_3", "J 提前 26 秒完成，整图却晚了 19.75 秒",
         "数据    holdout/events.csv    /    仅画重放中的 J、X、Y 三个计算区间。条末数字为完成时刻（秒）。")
    t(48, 122, "把 X 从 P2 移到 P0，局部预计 Q 从 106.25 降到 102 秒。评分时，Y 还没有排入日历。", 17, GRAY)
    for sec in (0, 32, 58, 80, 102, 126):
        x = 229 + 4.8 * sec
        t(x - 26, 163, sec, 14, GRAY, False, 52, 2)
        bar(x, 190, 1, 209, PALE)
    for j, (m, name) in enumerate((("full", "Full"), ("joint", "改放 X"))):
        top = 193 + j * 113
        t(48, top + 28, name, 18, NAVY, True)
        for i, (task, label, color) in enumerate((("5", "J", GREEN), ("6", "X", NAVY), ("7", "Y", HOT))):
            y = top + i * 33
            p, start, end = events[m, task]
            t(145, y - 1, f"{label}   P{p}", 15, color, True)
            bar(229 + 4.8 * start, y + 2, (end - start) * 4.8, 18, color)
            t(237 + 4.8 * end, y, f"{end:g}", 14, color, True)
    t(48, 432, "X 占用 P0 到第 102 秒，迫使 Y 从第 32 秒推迟到第 102 秒启动。", 19, HOT, True)

    page("结论与研究边界", "本轮证据支持安全剪枝降低调度开销",
         "复核入口    docs/step6_protocol.md    /    docs/step6_results.md    /    examples/step6/holdout/", dark=True)
    for i, (heading, detail) in enumerate([
            ("可核验的贡献", "联合链路容量与计算空隙，排除已证明落后的候选，保留 Full 的选择。"),
            ("当前边界", "联合评分在正式留出集零触发。模拟工期和真实集群性能仍是不同问题。"),
            ("下一项实验", "单独检验改放对后续任务的占槽影响，再冻结规则并使用全新留出集。")]):
        y = 137 + i * 102
        t(48, y, heading, 20, MINT, True)
        t(48, y + 39, detail, 18, WHITE)
    t(48, 448, "谢谢各位老师", 15, MINT, True)


def clean_metadata(path):
    # Saving a local deck adds the signed-in user's name to the OOXML metadata.
    result = BytesIO()
    with ZipFile(path) as source, ZipFile(result, "w") as target:
        for member in source.infolist():
            body = source.read(member)
            if member.filename == "docProps/core.xml":
                body = re.sub(rb"<cp:lastModifiedBy>[^<]*</cp:lastModifiedBy>", b"", body)
            target.writestr(member, body)
    path.write_bytes(result.getvalue())


def check_deck(path, notes):
    require(path.with_suffix(".pdf").read_bytes().startswith(b"%PDF-"), "missing PDF")
    with ZipFile(path) as archive:
        require(archive.testzip() is None, "damaged presentation")
        require(b"lastModifiedBy" not in archive.read("docProps/core.xml"), "personal metadata")
        pages = {s for s in archive.namelist() if re.fullmatch("ppt/slides/slide[0-9]+.xml", s)}
        require(len(pages) == len(notes), "wrong slide count")
        for i, note in enumerate(notes, 1):
            xml = ElementTree.fromstring(archive.read(f"ppt/notesSlides/notesSlide{i}.xml"))
            require(note in "".join(xml.itertext()), f"missing speaker note {i}")
    print("verified presentation, 11 notes and PDF header")


def build(output, notes, *stats):
    from win32com.client import DispatchEx

    output.mkdir(parents=True, exist_ok=False)
    path = output / "HCDS-defense.pptx"
    app = DispatchEx("PowerPoint.Application")
    presentation = app.Presentations.Add(False)
    try:
        compose(Deck(presentation, notes), *stats)
        require(presentation.Slides.Count == len(notes), "missing slide")
        presentation.BuiltInDocumentProperties("Author").Value = "HCDS"
        presentation.SaveAs(str(path), 24)
        presentation.SaveAs(str(path.with_suffix(".pdf")), 32)
    finally:
        presentation.Saved = -1
        presentation.Close()

    clean_metadata(path)
    check_deck(path, notes)
    print(path)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument("--check", action="store_true", help="verify data, notes and published deck")
    action.add_argument("--output", type=Path, help="new directory, Windows PowerPoint required")
    args = parser.parse_args()
    inputs = evidence()
    print("verified 11 speaker notes, holdout records, gap proof and counterexample")
    if args.output:
        build(args.output.resolve(), *inputs)
    else:
        check_deck(NOTES.with_name("HCDS-defense.pptx"), inputs[0])
