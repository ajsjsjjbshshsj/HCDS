"""Render the result supplement from the checked numeric tables."""
import argparse
from inputs811 import HERE, read, require

OUT=HERE.parents[1]/"docs"/"step811_tables.md"
NAME={"general":"通用","sync":"同步","strict":"严格转换","ms1_native":"1 ms 原带宽",
      "ms1_high":"1 ms 高 CCR","ms10_native":"10 ms 原带宽","ms10_high":"10 ms 高 CCR"}


def render():
    tables=HERE/"tables"
    effects=read(tables/"effects.csv")
    f=[r for r in effects if r["support"]]
    require(len(f)==18,"missing formal intervals")
    lines=["# Step 8.11 配对结果附表","",
           "[实验解读](step811_results.md) · [预设协议](step811_protocol.md) · "
           "[全部数值](../examples/adaptive811/tables/)","",
           "## 十八项正式工期比较","",
           "R 为参照工期除以 fast 工期，按基础图等权取几何均值。改善为 1−1/R。"
           "区间均为 R 的区间，下界严格大于 1 才支持改善。胜平负从 fast 看。"
           "尾部损失为 fast/参照−1，负数表示仍有改善。","",
           "| 层 | 参照 | R | 改善 | 95% 区间 | 校正区间 | 支持 | 胜/平/负 | 超 10% | p95 损失 | 最大损失 |",
           "|---|---|---:|---:|---|---|---|---|---:|---:|---:|"]
    for r in f:
        lines.append(f'| {NAME[r["layer"]]} | {r["a"]} | {float(r["ratio"]):.4f} | '
                     f'{float(r["reduction"]):.2%} | {float(r["lo"]):.4f}～{float(r["hi"]):.4f} | '
                     f'{float(r["adjlo"]):.4f}～{float(r["adjhi"]):.4f} | '
                     f'{"是" if r["support"]=="1" else "否"} | {r["wins"]}/{r["ties"]}/{r["losses"]} | '
                     f'{r["over10"]} | {float(r["p95"]):.2%} | {float(r["max_loss"]):.2%} |')
    lines+=["","## 最差配置","","两个极值分别取最大相对损失和最大秒数差。相等按配置名取首个。","",
            "| 层 | 参照 | 相对最差 | 绝对最差 | 最多增加的模拟秒数 |","|---|---|---|---|---:|"]
    for r in f:
        lines.append(f'| {NAME[r["layer"]]} | {r["a"]} | {r["worst"]} | {r["absolute"]} | '
                     f'{float(r["max_seconds"]):.3f} |')
    lines+=["","## 公开来源","","严格转换只有 1 个来源。其余 14 个来源分别按运行时间插补值与带宽分层。"
            "各行有来源重叠，不合并计算区间。","",
            "| 层 | 参照 | 配置数 | 改善 | 胜/平/负 | 超 10% | 最大损失 | 相对最差 |",
            "|---|---|---:|---:|---|---:|---:|---|"]
    for r in effects:
        if r["layer"] in ("general","sync") or r["b"]!="fast" or r["a"] not in (
                "full","guard6","serial","peft","open_s","fixed_s"):
            continue
        lines.append(f'| {NAME[r["layer"]]} | {r["a"]} | {r["n"]} | {float(r["reduction"]):.3%} | '
                     f'{r["wins"]}/{r["ties"]}/{r["losses"]} | {r["over10"]} | '
                     f'{float(r["max_loss"]):.2%} | {r["worst"]} |')
    lines+=["","## 实际规划成本","","每个配置每种方法用八次计时中位数。耗时比按组等权，"
            "与两个跨配置中位数直接相除可能不同。B 较慢的例数按配置计。","",
            "| 层 | A | B | T(A)/T(B) | A 中位 μs | B 中位 μs | B 较慢 |",
            "|---|---|---|---:|---:|---:|---:|"]
    for r in read(tables/"cost.csv"):
        lines.append(f'| {NAME[r["layer"]]} | {r["a"]} | {r["b"]} | {float(r["ratio"]):.4f} | '
                     f'{float(r["median_a_us"]):.1f} | {float(r["median_b_us"]):.1f} | '
                     f'{r["slower"]}/{r["n"]} |')
    return "\n".join(lines)+"\n"


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--check",action="store_true")
    if p.parse_args().check:
        require(OUT.read_text(encoding="utf-8")==render(),"supplement drift")
    else:
        OUT.write_text(render(),encoding="utf-8")
