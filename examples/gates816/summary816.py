"""Generate the tables using the preregistered comparison first."""
import argparse
from study816 import HERE, ROOT, read, require

OUT=ROOT/"docs/step816_tables.md"
NAMES={"general":"通用","sync":"同步","skew":"偏斜","mixed":"混合","combined":"合计",
       "all":"两网","rack":"机架","direct":"直连"}


def label(r):
    return NAMES[r["layer"]]+"/"+NAMES[r["network"]]


def render():
    root=HERE/"tables"
    rows=read(root/"timing.csv")
    index={(r["layer"],r["network"],r["ref"],r["target"],r["phase"]):r for r in rows}
    formal=[r for r in rows if r["support"]!=""]
    require(len(formal)==32,"prespecified contrasts")
    doc=["# Step 8.16　配对区间、激活与尾部","",
         "[预先协议](step816_protocol.md) · [研究结果](step816_results.md) · [复算与字段](../examples/gates816/README.md)","",
         "## 相对 adaptive 的 32 项正式比较","",
         "R 为同区组的参照时间除以 adaptive 时间，先取对数再按配置取中位、按基础图等权。"
         "两网包含机架。缩短率 1−1/R，负值为减速。旧口径先按方法合并八次取中位。"
         "j 和 s 后分别用 0、1、a 表示关闭、固定开启、自适应。","",
         "| 分层 | 参照 | 图数 | R | 95% 区间 | 同时区间 | 缩短率 | 进程 1 / 2 的 R | 旧口径 R | 支持加速 |",
         "|---|---|---:|---:|---|---|---:|---|---:|---|"]
    for r in formal:
        def ratio(phase):
            return float(index[r["layer"],r["network"],r["ref"],"adaptive",phase]["effect"])
        doc.append(f'| {label(r)} | {r["ref"]} | {r["groups"]} | {float(r["effect"]):.4f} | '
                   f'[{float(r["lo"]):.4f}, {float(r["hi"]):.4f}] | '
                   f'[{float(r["adjlo"]):.4f}, {float(r["adjhi"]):.4f}] | {float(r["reduction"]):.2%} | '
                   f'{ratio("1"):.4f} / {ratio("2"):.4f} | {ratio("pooled"):.4f} | '
                   f'{"是" if r["support"]=="1" else "否"} |')
    doc+=["","## 同批基准与相对损失","",
          "p95 与最差相对值取区组配对后配置损失，最大绝对差按配置中位差选择。"
          "合计含两种压力层，配置只计一次。各层直连、偏斜与混合只作描述。","",
          "| 分层 | 参照 → 目标 | 快/平/慢 | p95 | 最差相对值 | 配置 | 最大差 μs | 配置 |",
          "|---|---|---|---:|---:|---|---:|---|"]
    for r in rows:
        if r["phase"]!="both" or (r["ref"],r["target"]) not in (
                ("repair_stop","exact"),("repair_stop","adaptive"),("exact","adaptive"),("once","adaptive")):
            continue
        doc.append(f'| {label(r)} | {r["ref"]} → {r["target"]} | {r["wins"]}/{r["ties"]}/{r["losses"]} | '
                   f'{float(r["p95"]):.2%} | {float(r["max_loss"]):.2%} | {r["worst"]} | '
                   f'{float(r["max_delta"]):.1f} | {r["absolute"]} |')
    doc+=["","## 固定 P 后 J 与 S 的交叉消融","",
          "仅列两网，时间相对同底座固定双开的 j1s1。各行独立运行。S 只在已完成构造的轮中选择。"
          "参照行的缩短率定义为零。对应的每个开关差分见 [changes.csv](../examples/gates816/tables/changes.csv)。","",
          "| 层 | 方案 | J 开启/轮 | S 允许/构造完成 | 实查 S | S 判败 | 试排 | 传播 | 相对双开缩短 |",
          "|---|---|---:|---:|---:|---:|---:|---:|---:|"]
    for r in read(root/"coverage.csv"):
        if r["network"]!="all" or r["layer"]=="combined" or not r["join"]:
            continue
        # The reference-to-target values must come from matched clocks.
        effect=index[r["layer"],"all","j1s1",r["method"],"both"] if r["method"]!="j1s1" else None
        shrink=float(effect["reduction"]) if effect else 0.
        doc.append(f'| {label(r)} | {r["method"]} | {r["join"]}/{r["rounds"]} | '
                   f'{r["seal"]}/{r["eligible_s"]} | {r["checks"]} | {r["stop5"]} | '
                   f'{r["trials"]} | {r["sweeps"]} | {shrink:.2%} |')
    doc+=["","## 机会与漏检","",
          "J 在关闭 S 时核对有无新增停止或更早停止，S 固定同一个自动 J。"
          "一次判败可能只节省一遍扫描，也可能节省多遍。","",
          "| 层 | J 启用 | J 命中 / 漏检 | 少试排 / 错失 | S 允许 / 到达 | S 命中 / 漏检 | 少传播 / 错失 |",
          "|---|---:|---:|---:|---:|---:|---:|"]
    opportunities=read(root/"opportunities.csv")
    for layer in ("general","sync","skew","mixed","combined"):
        group=[r for r in opportunities if layer=="combined" or r["layer"]==layer]
        def total(k):
            return sum(int(r[k]) for r in group)
        doc.append(f'| {NAMES[layer]} | {total("join")}/{len(group)} | {total("j_hit")} / {total("j_miss")} | '
                   f'{total("trials_saved")} / {total("trials_missed")} | {total("seal")} / {total("eligible_s")} | '
                   f'{total("s_hit")} / {total("s_miss")} | {total("sweeps_saved")} / {total("sweeps_missed")} |')
    doc+=["","## 共同参照与分进程敏感性","",
          "按全部 416 配置描述。持续减速要求主口径和两个进程都慢。","",
          "| 参照 → 目标 | 配对缩短 | p95 | 最差 | 减速数 | 持续减速 | 旧口径减速 | 旧口径最差 |",
          "|---|---:|---:|---:|---:|---:|---:|---:|"]
    points=read(root/"sensitivity.csv")
    for a,b in (("repair_stop","exact"),("repair_stop","adaptive"),("exact","adaptive"),("once","adaptive")):
        x,y=(index["combined","all",a,b,z] for z in ("both","pooled"))
        stable=sum(int(r["slower_both"]) for r in points if r["ref"]==a and r["target"]==b)
        doc.append(f'| {a} → {b} | {float(x["reduction"]):.3%} | {float(x["p95"]):.2%} | '
                   f'{float(x["max_loss"]):.2%} | {x["losses"]} | {stable} | {y["losses"]} | '
                   f'{float(y["max_loss"]):.2%} |')
    return "\n".join(doc)+"\n"


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--check",action="store_true")
    if p.parse_args().check:
        require(OUT.read_text(encoding="utf8")==render(),"table drift")
    else:
        OUT.write_text(render(),encoding="utf8",newline="\n")
