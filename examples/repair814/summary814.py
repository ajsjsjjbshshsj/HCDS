"""Paired confidence intervals and diagnostic tables from checked CSV files."""
import argparse
from study814 import HERE, read, require

OUT=HERE.parents[1]/"docs"/"step814_tables.md"
FAMILY={"general":"通用","sync":"同步","skew":"偏斜"}
NET={"direct":"直连","rack":"机架"}


def render():
    root=HERE/"tables"
    rows=read(root/"effects.csv")+read(root/"timing.csv")
    main=[r for r in rows if r["support"]]
    require(len(main)==20,"missing comparison")
    doc=["# Step 8.14　配对结果附表","",
         "[结果](step814_results.md) · [协议](step814_protocol.md) · [全部数值](../examples/repair814/tables/)","",
         "## 机架两层正式比较","",
         "E 为每例六个多机轮的平均绝对误差，报告参照减稳定值的秒数。"
         "M、T 报告参照除以 repair_stop 的比值 R，改善为 1−1/R。"
         "区间按基础图配对，校正覆盖 20 项。胜平负从新方法看。","",
         "| 层 | 指标 | 参照 | 效应 | 改善 | 95% 区间 | 同时区间 | 支持 | 胜/平/负 |",
         "|---|---|---|---:|---:|---|---|---|---|"]
    for r in main:
        def ci(a,b):
            return f'{float(r[a]):.6f}～{float(r[b]):.6f}'
        effect=float(r["effect"])
        improve=f'{effect:.3f} s' if r["metric"]=="E" else f'{float(r["reduction"]):.3%}'
        doc.append(f'| {FAMILY[r["layer"]]} | {r["metric"]} | {r["ref"]} | {effect:.6f} | {improve} | '
                   f'{ci("lo","hi")} | {ci("adjlo","adjhi")} | {"是" if r["support"]=="1" else "否"} | '
                   f'{r["wins"]}/{r["ties"]}/{r["losses"]} |')
    doc+=["","## 整图工期与规划耗时的尾部","","损失为新方法除以参照减 1。差值为新方法减参照。"
          "M 用模拟秒，T 用宿主机微秒。并列列出按名称排序的首例。","",
          "| 层 | 指标 | 参照 | p95 损失 | 最大损失 | 相对最差 | 最大差值 | 差值最差 |",
          "|---|---|---|---:|---:|---|---:|---|"]
    for r in main:
        if r["metric"]!="E":
            doc.append(f'| {FAMILY[r["layer"]]} | {r["metric"]} | {r["ref"]} | {float(r["p95"]):.3%} | '
                       f'{float(r["max_loss"]):.3%} | {r["worst"]} | {float(r["max_delta"]):.3f} | {r["absolute"]} |')
    doc+=["","## 全部预测误差","","按多机轮计数。residual 记录仍有申请逆序的轮数，原规划不适用。","",
          "| 层 | 网络 | 阶段 | 误差非零/总轮 | MAE 秒 | p95 秒 | 最大秒 | residual |",
          "|---|---|---|---|---:|---:|---:|---:|"]
    for r in read(root/"predictions.csv"):
        doc.append(f'| {FAMILY[r["layer"]]} | {NET[r["network"]]} | {r["stage"]} | {r["wrong"]}/{r["n"]} | '
                   f'{float(r["mae"]):.3f} | {float(r["p95"]):.3f} | {float(r["maximum"]):.3f} | {r["residual"]} |')
    doc+=["","## 六个分层的同口径对照","","下表按配置取中位数，改善按组等权配对，二者不能直接相除。"
          "M 用模拟秒，T 用宿主机微秒。包含额外的描述性比较。","",
          "| 层 | 网络 | 指标 | 参照 | 参照中位 | 新法中位 | 改善 | 胜/平/负 | 最大损失 |",
          "|---|---|---|---|---:|---:|---:|---|---:|"]
    for r in rows:
        if r["target"]!="repair_stop" or r["phase"]!="both" or r["ref"] not in (
                "chain_stop","zero7","zero_stop","repair_all","repair_slot","floor_stop","first_raw","once_raw","twice_raw"):
            continue
        doc.append(f'| {FAMILY[r["layer"]]} | {NET[r["network"]]} | {r["metric"]} | {r["ref"]} | '
                   f'{float(r["a"]):.2f} | {float(r["b"]):.2f} | {float(r["reduction"]):.3%} | '
                   f'{r["wins"]}/{r["ties"]}/{r["losses"]} | {float(r["max_loss"]):.3%} |')
    return "\n".join(doc)+"\n"


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--check",action="store_true")
    if parser.parse_args().check:
        require(OUT.read_text(encoding="utf8")==render(),"supplement drift")
    else:
        OUT.write_text(render(),encoding="utf8")
