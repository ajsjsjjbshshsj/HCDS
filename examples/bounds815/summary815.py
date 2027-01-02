"""Render the prespecified contrasts and every marginal switch from the CSVs."""
import argparse
from study815 import HERE, ROOT, read, require

OUT=ROOT/"docs/step815_tables.md"
NAMES={"general":"通用","sync":"同步","skew":"偏斜","all":"两网","rack":"机架","direct":"直连"}


def label(r):
    return NAMES[r["layer"]]+"/"+NAMES[r["network"]]


def render():
    root=HERE/"tables"
    rows=read(root/"timing.csv")
    index={(r["layer"],r["network"],r["ref"],r["target"],r["phase"]):r for r in rows}
    formal=[r for r in rows if r["support"]!=""]
    require(len(formal)==24,"prespecified contrasts")
    doc=["# Step 8.15　配对计时、尾部风险和消融","",
         "由 [summary815.py](../examples/bounds815/summary815.py) 从[配对数据](../examples/bounds815/tables/timing.csv)生成。"
         "详见[冻结协议](step815_protocol.md)和[结果](step815_results.md)。","",
         "## 主方法 exact 的 24 项正式比较","",
         "R 为按基础图配对的参照耗时除以 exact 耗时。R 大于 1 表示 exact 更快。两网包含机架。"
         "P、J、S 分别对应 join_seal、probe_seal、probe_join 三个缺项对照。"
         "分进程为同口径 R 的诊断值。缩短率按 1−1/R 计算。","",
         "| 分层 | 参照 | 图数 | R | 95% 区间 | 同时区间 | 缩短率 | 进程 1 / 2 | 支持加速 |",
         "|---|---|---:|---:|---|---|---:|---|---|"]
    for r in formal:
        def ratio(phase):
            return float(index[r["layer"],r["network"],r["ref"],"exact",phase]["effect"])
        doc.append(f'| {label(r)} | {r["ref"]} | {r["groups"]} | {float(r["effect"]):.4f} | '
                   f'[{float(r["lo"]):.4f}, {float(r["hi"]):.4f}] | '
                   f'[{float(r["adjlo"]):.4f}, {float(r["adjhi"]):.4f}] | {float(r["reduction"]):.2%} | '
                   f'{ratio("1"):.4f} / {ratio("2"):.4f} | {"是" if r["support"]=="1" else "否"} |')
    doc+=["","## 配置级耗时与退化","",
          "每配置八次计时取中位数，表中依次为参照与 exact 的跨配置中位数。"
          "p95 和最差相对值为 exact/参照−1，绝对差为 exact−参照，负值表示仍有节省。直连和偏斜仅描述。","",
          "| 分层 | 参照 | T 中位数 μs | 快/平/慢 | p95 | 最差相对值 | 配置 | 最大差 μs | 配置 |",
          "|---|---|---|---|---:|---:|---|---:|---|"]
    for r in rows:
        if r["phase"]!="both" or r["target"]!="exact":
            continue
        doc.append(f'| {label(r)} | {r["ref"]} | {float(r["a"]):.1f} / {float(r["b"]):.1f} | '
                   f'{r["wins"]}/{r["ties"]}/{r["losses"]} | {float(r["p95"]):.2%} | '
                   f'{float(r["max_loss"]):.2%} | {r["worst"]} | {float(r["max_delta"]):.1f} | {r["absolute"]} |')
    doc+=["","## 固定其余项后的开关差分","",
          "两网合计。新增指原本未停的轮，提前指原已停止且任务数减少的轮。工作量差为关闭减开启。"
          "每个开关都在四种背景下验证，不能将四行相加。","",
          "| 层 | 开关 | 关闭 → 开启 | 新增 | 提前 | 少试排 | 少探测 | 少传播 | T 缩短率 |",
          "|---|---|---|---:|---:|---:|---:|---:|---:|"]
    for r in read(root/"changes.csv"):
        if r["network"]!="all":
            continue
        clock=index[r["layer"],"all",r["ref"],r["target"],"both"]
        doc.append(f'| {label(r)} | {r["flag"]} | {r["ref"]} → {r["target"]} | {r["added"]} | '
                   f'{r["earlier"]} | {r["trials"]} | {r["probes"]} | {r["sweeps"]} | '
                   f'{float(clock["reduction"]):.2%} |')
    doc+=["","## 完整修正与单次修正的工期","",
          "比较 once 和 exact 的独立模拟工期 M。改善按配对比计算。负的最小收益表示退化。","",
          "| 分层 | 完整修正胜/平/负 | M 缩短率 | 最小收益 | 最大收益案例 |",
          "|---|---|---:|---:|---|"]
    for r in read(root/"effects.csv"):
        if r["ref"]=="once":
            doc.append(f'| {label(r)} | {r["wins"]}/{r["ties"]}/{r["losses"]} | '
                       f'{float(r["reduction"]):.4%} | {-float(r["max_loss"]) or 0.:.4%} | {r["best"] if int(r["wins"]) else "无"} |')
    return "\n".join(doc)+"\n"


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--check",action="store_true")
    if p.parse_args().check:
        require(OUT.read_text(encoding="utf8")==render(),"table drift")
    else:
        OUT.write_text(render(),encoding="utf8",newline="\n")
