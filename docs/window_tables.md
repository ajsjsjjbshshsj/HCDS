# Step 8.8a　多窗判别、成本与退化明细

[统计协议](window_statistics.md) · [输入清单](../examples/extension/manifest.csv) · [生成脚本](../examples/extension/report_ext.py)

共 74 个基础图、206 个配置，已归档 3/3 个环境。下表列出运行调度器的 CPU。后文的处理器数指离散事件模型中的计算节点。同一宿主机的不同构建不能增加独立硬件样本数。

| 运行环境 | 角色 | 宿主机 CPU | 归档 |
|---|---:|---:|---:|
| 本机 MSVC | 正式 | Intel(R) Core(TM) i9-14900HX | [运行记录](../examples/extension/results/msvc/run.json) |
| GitHub Actions ARM | 正式 | Neoverse-N2 | [运行记录](../examples/extension/results/arm/run.json) |
| 本机 GCC | 探索 | Intel(R) Core(TM) i9-14900HX | [运行记录](../examples/extension/results/gcc/run.json) |

## join 主组的四项预定比较

R 为各配置的 A 与 B 耗时中位数之比，再跨配置取中位数。大于 1 表示右侧 B 较快。每个区间按基础图有放回重抽 20,000 次。两套正式环境共八项检验，调整下限须严格大于 1，且同一对照在 small 的中位比至少为 1/1.05、最小比至少为 1/1.20。按未舍入值判定。探索副本只列名义区间。

| 环境 | A/B | R | 95% 区间 | 99.375% 调整区间 | 小图中位 | 小图最小 | 判定 |
|---|---:|---:|---:|---:|---:|---:|---:|
| 本机 MSVC | fast/compact | 1.0558 | [1.0425, 1.0840] | [1.0367, 1.0868] | 1.0219 | 0.9566 | 通过 |
| 本机 MSVC | tight/compact | 0.9915 | [0.9882, 0.9988] | [0.9864, 1.0013] | 0.9824 | 0.8053 | 未通过 |
| 本机 MSVC | capacity/select | 1.0013 | [0.9954, 1.0064] | [0.9939, 1.0096] | 0.9915 | 0.9576 | 未通过 |
| 本机 MSVC | fast/select | 1.0694 | [1.0558, 1.0896] | [1.0480, 1.1005] | 1.0481 | 0.9707 | 通过 |
| GitHub Actions ARM | fast/compact | 1.0563 | [1.0411, 1.0760] | [1.0363, 1.0822] | 1.0235 | 0.9972 | 通过 |
| GitHub Actions ARM | tight/compact | 0.9878 | [0.9845, 0.9904] | [0.9834, 0.9911] | 0.9852 | 0.9592 | 未通过 |
| GitHub Actions ARM | capacity/select | 0.9949 | [0.9936, 0.9964] | [0.9935, 0.9975] | 0.9925 | 0.9801 | 未通过 |
| GitHub Actions ARM | fast/select | 1.0659 | [1.0488, 1.0920] | [1.0454, 1.1051] | 1.0364 | 1.0023 | 通过 |
| 本机 GCC | fast/compact | 1.0821 | [1.0620, 1.0979] | — | 1.0393 | 0.9871 | 探索 |
| 本机 GCC | tight/compact | 0.9822 | [0.9799, 0.9879] | — | 0.9784 | 0.9515 | 探索 |
| 本机 GCC | capacity/select | 0.9939 | [0.9911, 0.9983] | — | 0.9940 | 0.9685 | 探索 |
| 本机 GCC | fast/select | 1.0822 | [1.0695, 1.1216] | — | 1.0627 | 0.9963 | 探索 |

两个正式环境均满足约束的配对共 2 项。fast/compact、fast/select。

## 分层与模拟规模

join 按模拟处理器数分解，public 按应用来源分解。子层和上层不可累加。

| 层 | 基础组 | 配置 | 任务数 | 模拟处理器 | 拓扑 |
|---|---:|---:|---:|---:|---:|
| join | 48 | 144 | 100～100 | 8、16、32 | last、middle |
| join_p8 | 48 | 48 | 100～100 | 8 | last、middle |
| join_p16 | 48 | 48 | 100～100 | 16 | last、middle |
| join_p32 | 48 | 48 | 100～100 | 32 | last、middle |
| small | 12 | 24 | 50～50 | 8 | direct、middle |
| large | 6 | 6 | 1500～1500 | 8 | middle |
| public | 8 | 32 | 48～378 | 8、16 | direct、middle |
| cycles | 4 | 16 | 67～201 | 8、16 | direct、middle |
| pypsa | 4 | 16 | 48～378 | 8、16 | direct、middle |

## 读表约定

每个环境先列工作量。新增为 fast 相对 tight 额外排除的位置数，compact 在相同位置给出相同判败。select 的保留与漏过分别计实际获得和放弃的额外排除机会。扫描数是工作计数，不同路径可能一次覆盖多个端点窗。日历查询和试排跳数的单次成本不同。试排跳数中 fast 与 compact 相同，故只列 fast。

各层的八组直接配对给出名义 95% 区间。Δ 为逐例 A 减 B 的纳秒差再取中位数，换算成微秒。快、平、慢按 B 计配置数，翻转依次报告 AB 与 BA、两进程分别落在 1 两侧的配置数。最小 R 和最大绝对多耗各自选例，并列取编号最小的配置。最小 R 可大于 1，无损失则多耗栏留横线。各层的最差实例可回查逐例表的两端时长、顺序和进程比值。

## 本机 MSVC

[工作量](../examples/extension/results/msvc/work.csv) · [逐例](../examples/extension/results/msvc/cases.csv) · [全部统计量](../examples/extension/results/msvc/summary.csv)

| 层 | 试排 full → capacity → tight | 新增 | 保留 | 漏过 | 扫描 fast → compact → select | 查询 tight → fast → compact → select | 试排跳 tight → fast → select |
|---|---:|---:|---:|---:|---:|---:|---:|
| join | 268,800 → 70,732 → 69,800 | 2917 | 839 | 2078 | 329,120 → 12,122 → 2,439 | 279,354 → 796,557 → 315,948 → 287,865 | 837,942 → 747,466 → 796,437 |
| join_p8 | 38,400 → 11,736 → 11,464 | 241 | 74 | 167 | 46,240 → 2,370 → 613 | 26,723 → 103,000 → 32,030 → 28,242 | 118,999 → 110,574 → 114,434 |
| join_p16 | 76,800 → 21,867 → 21,500 | 676 | 178 | 498 | 103,590 → 3,175 → 507 | 76,875 → 240,071 → 86,589 → 79,125 | 246,978 → 228,815 → 237,535 |
| join_p32 | 153,600 → 37,129 → 36,836 | 2000 | 587 | 1413 | 179,290 → 6,577 → 1,319 | 175,756 → 453,486 → 197,329 → 180,498 | 471,965 → 408,077 → 444,468 |
| small | 9,600 → 3,467 → 3,443 | 40 | 9 | 31 | 7,870 → 279 → 36 | 5,386 → 18,716 → 6,076 → 5,537 | 23,030 → 21,921 → 22,625 |
| large | 72,000 → 20,462 → 19,651 | 517 | 177 | 340 | 172,072 → 7,064 → 1,335 | 69,027 → 397,630 → 84,913 → 74,736 | 439,380 → 413,853 → 427,431 |
| public | 57,072 → 6,306 → 6,306 | 0 | 0 | 0 | 3,070 → 301 → 0 | 3,227 → 7,098 → 3,578 → 3,270 | 23,860 → 23,860 → 23,860 |
| cycles | 25,680 → 2,778 → 2,778 | 0 | 0 | 0 | 1,222 → 32 → 0 | 1,066 → 2,674 → 1,117 → 1,085 | 7,028 → 7,028 → 7,028 |
| pypsa | 31,392 → 3,528 → 3,528 | 0 | 0 | 0 | 1,848 → 269 → 0 | 2,161 → 4,424 → 2,461 → 2,185 | 16,832 → 16,832 → 16,832 |

### 本机 MSVC · join

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.2160 | [1.2003, 1.2325] | 648.7000 | 144/0/0 | 1/2 | 1.0388 · `join_100_k16_s880130_p32_middle_spread_mixed_blocked_d0` | — |
| tight/fast | 0.9377 | [0.9198, 0.9507] | -132.4000 | 13/0/131 | 14/21 | 0.7603 · `join_100_k16_s880110_p16_middle_burst_mixed_blocked_d0` | 3058.6500 · `join_100_k32_s880143_p32_middle_burst_mixed_blocked_d0` |
| fast/compact | 1.0558 | [1.0425, 1.0840] | 128.0250 | 138/0/6 | 14/17 | 0.9676 · `join_100_k4_s880124_p8_middle_burst_mixed_blocked_d0` | 182.4500 · `join_100_k32_s880107_p32_last_spread_mixed_blocked_d0` |
| tight/compact | 0.9915 | [0.9882, 0.9988] | -13.3000 | 58/0/86 | 46/50 | 0.9172 · `join_100_k8_s880117_p16_last_burst_mixed_blocked_d0` | 1052.4500 · `join_100_k32_s880143_p32_middle_burst_mixed_blocked_d0` |
| capacity/select | 1.0013 | [0.9954, 1.0064] | 1.3000 | 76/0/68 | 60/64 | 0.8416 · `join_100_k4_s880104_p32_last_spread_mixed_blocked_d0` | 565.4000 · `join_100_k4_s880104_p32_last_spread_mixed_blocked_d0` |
| fast/select | 1.0694 | [1.0558, 1.0896] | 135.4250 | 132/0/12 | 16/17 | 0.9022 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` | 1024.7000 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` |
| compact/select | 1.0080 | [1.0037, 1.0119] | 10.1250 | 91/0/53 | 59/60 | 0.8497 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` | 1611.7500 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` |
| tight/select | 0.9983 | [0.9936, 1.0034] | -2.8250 | 66/0/78 | 59/65 | 0.9241 · `join_100_k16_s880138_p16_last_spread_mixed_blocked_d0` | 299.3000 · `join_100_k16_s880114_p32_middle_spread_mixed_blocked_d0` |

### 本机 MSVC · join_p8

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.2145 | [1.1961, 1.2370] | 255.3500 | 48/0/0 | 1/0 | 1.0754 · `join_100_k16_s880130_p8_middle_spread_mixed_blocked_d0` | — |
| tight/fast | 0.9125 | [0.8918, 0.9242] | -124.9250 | 3/0/45 | 2/2 | 0.8019 · `join_100_k16_s880146_p8_middle_spread_mixed_blocked_d0` | 777.4000 · `join_100_k32_s880111_p8_middle_burst_mixed_blocked_d0` |
| fast/compact | 1.0862 | [1.0594, 1.0980] | 96.8750 | 47/0/1 | 3/3 | 0.9676 · `join_100_k4_s880124_p8_middle_burst_mixed_blocked_d0` | 23.0500 · `join_100_k4_s880124_p8_middle_burst_mixed_blocked_d0` |
| tight/compact | 0.9808 | [0.9760, 0.9892] | -16.8500 | 9/0/39 | 12/15 | 0.9338 · `join_100_k16_s880142_p8_middle_burst_mixed_blocked_d0` | 194.4500 · `join_100_k32_s880115_p8_middle_spread_mixed_blocked_d0` |
| capacity/select | 0.9959 | [0.9922, 1.0030] | -2.9750 | 21/0/27 | 19/19 | 0.9384 · `join_100_k32_s880127_p8_middle_burst_mixed_blocked_d0` | 197.6500 · `join_100_k32_s880127_p8_middle_burst_mixed_blocked_d0` |
| fast/select | 1.0994 | [1.0815, 1.1206] | 102.8500 | 47/0/1 | 3/1 | 0.9675 · `join_100_k4_s880136_p8_last_spread_mixed_blocked_d0` | 17.4000 · `join_100_k4_s880136_p8_last_spread_mixed_blocked_d0` |
| compact/select | 1.0097 | [1.0046, 1.0130] | 9.1500 | 36/0/12 | 22/16 | 0.9538 · `join_100_k8_s880125_p8_middle_burst_mixed_blocked_d0` | 59.6000 · `join_100_k8_s880125_p8_middle_burst_mixed_blocked_d0` |
| tight/select | 0.9908 | [0.9864, 0.9971] | -7.5500 | 15/0/33 | 13/19 | 0.9477 · `join_100_k4_s880112_p8_middle_spread_mixed_blocked_d0` | 59.5500 · `join_100_k32_s880111_p8_middle_burst_mixed_blocked_d0` |

### 本机 MSVC · join_p16

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.2125 | [1.1833, 1.2435] | 470.6500 | 48/0/0 | 0/1 | 1.0792 · `join_100_k8_s880113_p16_middle_spread_mixed_blocked_d0` | — |
| tight/fast | 0.9419 | [0.9119, 0.9589] | -173.5000 | 0/0/48 | 2/5 | 0.7603 · `join_100_k16_s880110_p16_middle_burst_mixed_blocked_d0` | 1404.6500 · `join_100_k32_s880127_p16_middle_burst_mixed_blocked_d0` |
| fast/compact | 1.0638 | [1.0480, 1.0868] | 141.1750 | 46/0/2 | 6/6 | 0.9849 · `join_100_k4_s880120_p16_last_spread_mixed_blocked_d0` | 25.1500 · `join_100_k16_s880134_p16_last_burst_mixed_blocked_d0` |
| tight/compact | 0.9955 | [0.9872, 1.0084] | -8.8250 | 21/0/27 | 24/21 | 0.9172 · `join_100_k8_s880117_p16_last_burst_mixed_blocked_d0` | 257.8000 · `join_100_k32_s880115_p16_middle_spread_mixed_blocked_d0` |
| capacity/select | 1.0037 | [0.9911, 1.0122] | 9.8250 | 27/0/21 | 20/20 | 0.9411 · `join_100_k32_s880143_p16_middle_burst_mixed_blocked_d0` | 489.8000 · `join_100_k32_s880143_p16_middle_burst_mixed_blocked_d0` |
| fast/select | 1.0679 | [1.0444, 1.0898] | 146.9750 | 48/0/0 | 4/4 | 1.0046 · `join_100_k8_s880101_p16_last_burst_mixed_blocked_d0` | — |
| compact/select | 1.0093 | [0.9990, 1.0194] | 22.1000 | 30/0/18 | 18/27 | 0.8848 · `join_100_k32_s880139_p16_last_spread_mixed_blocked_d0` | 575.0000 · `join_100_k32_s880139_p16_last_spread_mixed_blocked_d0` |
| tight/select | 1.0052 | [0.9990, 1.0100] | 12.6000 | 29/0/19 | 25/21 | 0.9241 · `join_100_k16_s880138_p16_last_spread_mixed_blocked_d0` | 232.6500 · `join_100_k16_s880138_p16_last_spread_mixed_blocked_d0` |

### 本机 MSVC · join_p32

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.2190 | [1.2002, 1.2418] | 1162.2250 | 48/0/0 | 0/1 | 1.0388 · `join_100_k16_s880130_p32_middle_spread_mixed_blocked_d0` | — |
| tight/fast | 0.9713 | [0.9546, 0.9871] | -114.1250 | 10/0/38 | 10/14 | 0.8503 · `join_100_k32_s880127_p32_middle_burst_mixed_blocked_d0` | 3058.6500 · `join_100_k32_s880143_p32_middle_burst_mixed_blocked_d0` |
| fast/compact | 1.0342 | [1.0261, 1.0420] | 170.6250 | 45/0/3 | 5/8 | 0.9815 · `join_100_k32_s880107_p32_last_spread_mixed_blocked_d0` | 182.4500 · `join_100_k32_s880107_p32_last_spread_mixed_blocked_d0` |
| tight/compact | 1.0071 | [0.9939, 1.0226] | 32.6750 | 28/0/20 | 10/14 | 0.9380 · `join_100_k32_s880143_p32_middle_burst_mixed_blocked_d0` | 1052.4500 · `join_100_k32_s880143_p32_middle_burst_mixed_blocked_d0` |
| capacity/select | 1.0037 | [0.9983, 1.0134] | 22.7250 | 28/0/20 | 21/25 | 0.8416 · `join_100_k4_s880104_p32_last_spread_mixed_blocked_d0` | 565.4000 · `join_100_k4_s880104_p32_last_spread_mixed_blocked_d0` |
| fast/select | 1.0368 | [1.0149, 1.0598] | 173.0250 | 37/0/11 | 9/12 | 0.9022 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` | 1024.7000 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` |
| compact/select | 1.0021 | [0.9909, 1.0127] | 8.7500 | 25/0/23 | 19/17 | 0.8497 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` | 1611.7500 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` |
| tight/select | 0.9952 | [0.9870, 1.0053] | -21.6750 | 22/0/26 | 21/25 | 0.9443 · `join_100_k4_s880132_p32_last_burst_mixed_blocked_d0` | 299.3000 · `join_100_k16_s880114_p32_middle_spread_mixed_blocked_d0` |

### 本机 MSVC · small

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.1601 | [1.1349, 1.2546] | 94.5500 | 24/0/0 | 1/0 | 1.0651 · `join_50_k4_s880200_p8_middle_burst_mixed_blocked_d0` | — |
| tight/fast | 0.9523 | [0.9228, 0.9604] | -25.2000 | 1/0/23 | 3/2 | 0.8138 · `join_50_k8_s880209_p8_middle_burst_mixed_blocked_d0` | 328.7500 · `join_50_k32_s880207_p8_middle_spread_mixed_blocked_d0` |
| fast/compact | 1.0219 | [1.0156, 1.0329] | 12.2000 | 19/0/5 | 6/7 | 0.9566 · `join_50_k8_s880209_p8_middle_burst_mixed_blocked_d0` | 38.9500 · `join_50_k8_s880209_p8_middle_burst_mixed_blocked_d0` |
| tight/compact | 0.9824 | [0.9755, 0.9899] | -8.1000 | 4/0/20 | 7/10 | 0.8053 · `join_50_k8_s880209_p8_middle_burst_mixed_blocked_d0` | 192.0500 · `join_50_k8_s880209_p8_middle_burst_mixed_blocked_d0` |
| capacity/select | 0.9915 | [0.9784, 0.9977] | -4.0750 | 5/0/19 | 8/8 | 0.9576 · `join_50_k16_s880202_p8_direct_burst_mixed_blocked_d0` | 29.3500 · `join_50_k16_s880206_p8_middle_spread_mixed_blocked_d0` |
| fast/select | 1.0481 | [1.0404, 1.0587] | 19.9000 | 22/0/2 | 1/2 | 0.9707 · `join_50_k16_s880210_p8_direct_burst_mixed_blocked_d0` | 10.6500 · `join_50_k16_s880210_p8_direct_burst_mixed_blocked_d0` |
| compact/select | 1.0114 | [1.0026, 1.0213] | 6.0750 | 18/0/6 | 9/11 | 0.9619 · `join_50_k32_s880203_p8_direct_burst_mixed_blocked_d0` | 27.6500 · `join_50_k32_s880211_p8_middle_burst_mixed_blocked_d0` |
| tight/select | 0.9875 | [0.9802, 0.9971] | -4.6500 | 5/0/19 | 7/7 | 0.9591 · `join_50_k4_s880208_p8_direct_burst_mixed_blocked_d0` | 52.6000 · `join_50_k32_s880203_p8_middle_burst_mixed_blocked_d0` |

### 本机 MSVC · large

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.2873 | [1.2451, 1.3402] | 11436.9250 | 6/0/0 | 0/0 | 1.2309 · `join_1500_k16_s880302_p8_middle_spread_mixed_blocked_d0` | — |
| tight/fast | 0.8145 | [0.8041, 0.8391] | -8677.9750 | 0/0/6 | 0/0 | 0.7969 · `join_1500_k32_s880303_p8_middle_spread_mixed_blocked_d0` | 13688.2500 · `join_1500_k32_s880303_p8_middle_spread_mixed_blocked_d0` |
| fast/compact | 1.2022 | [1.1642, 1.2231] | 7972.9500 | 6/0/0 | 0/0 | 1.1441 · `join_1500_k16_s880302_p8_middle_spread_mixed_blocked_d0` | — |
| tight/compact | 1.0094 | [0.9863, 1.0148] | 417.8750 | 4/0/2 | 5/2 | 0.9855 · `join_1500_k16_s880302_p8_middle_spread_mixed_blocked_d0` | 384.7500 · `join_1500_k16_s880302_p8_middle_spread_mixed_blocked_d0` |
| capacity/select | 1.0101 | [0.9901, 1.0210] | 314.6500 | 4/0/2 | 4/2 | 0.9878 · `join_1500_k32_s880303_p8_middle_spread_mixed_blocked_d0` | 692.4000 · `join_1500_k32_s880303_p8_middle_spread_mixed_blocked_d0` |
| fast/select | 1.2203 | [1.1770, 1.2408] | 8711.5000 | 6/0/0 | 0/0 | 1.1712 · `join_1500_k16_s880300_p8_middle_burst_mixed_blocked_d0` | — |
| compact/select | 1.0074 | [0.9825, 1.0215] | 193.9750 | 4/0/2 | 1/3 | 0.9759 · `join_1500_k32_s880305_p8_middle_burst_mixed_blocked_d0` | 1269.7500 · `join_1500_k32_s880305_p8_middle_burst_mixed_blocked_d0` |
| tight/select | 0.9929 | [0.9874, 0.9981] | -266.5000 | 0/0/6 | 4/4 | 0.9853 · `join_1500_k32_s880303_p8_middle_spread_mixed_blocked_d0` | 886.0000 · `join_1500_k32_s880303_p8_middle_spread_mixed_blocked_d0` |

### 本机 MSVC · public

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.5356 | [1.4101, 1.5938] | 516.5250 | 32/0/0 | 0/0 | 1.1544 · `public_cycles_1l1c_p16_direct` | — |
| tight/fast | 0.9858 | [0.9761, 0.9925] | -19.4500 | 5/0/27 | 11/13 | 0.9170 · `public_pypsa_n012_p8_middle` | 166.6500 · `public_pypsa_n012_p8_middle` |
| fast/compact | 1.0073 | [1.0012, 1.0151] | 10.0000 | 21/0/11 | 17/14 | 0.9596 · `public_pypsa_n032_p16_middle` | 377.5000 · `public_pypsa_n032_p16_middle` |
| tight/compact | 0.9957 | [0.9901, 1.0009] | -3.4750 | 13/0/19 | 12/13 | 0.9585 · `public_cycles_1l2c_p16_middle` | 97.7500 · `public_pypsa_n032_p16_middle` |
| capacity/select | 0.9972 | [0.9906, 1.0079] | -2.0250 | 15/0/17 | 9/11 | 0.9597 · `public_cycles_1l2c_p16_direct` | 240.8500 · `public_pypsa_n032_p16_direct` |
| fast/select | 1.0100 | [1.0003, 1.0213] | 13.1000 | 21/0/11 | 12/14 | 0.9497 · `public_cycles_2l1c_p16_middle` | 105.5000 · `public_pypsa_n012_p16_direct` |
| compact/select | 1.0041 | [1.0016, 1.0132] | 3.3000 | 20/0/12 | 18/11 | 0.9638 · `public_pypsa_n032_p16_middle` | 320.4500 · `public_pypsa_n032_p16_middle` |
| tight/select | 0.9959 | [0.9869, 1.0043] | -4.7500 | 13/0/19 | 10/10 | 0.9196 · `public_cycles_2l1c_p16_middle` | 169.8000 · `public_cycles_2l1c_p16_middle` |

### 本机 MSVC · cycles

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.4101 | [1.3840, 1.4506] | 445.7250 | 16/0/0 | 0/0 | 1.1544 · `public_cycles_1l1c_p16_direct` | — |
| tight/fast | 0.9822 | [0.9750, 0.9972] | -17.5750 | 3/0/13 | 5/7 | 0.9366 · `public_cycles_1l2c_p8_middle` | 58.7500 · `public_cycles_1l3c_p16_direct` |
| fast/compact | 1.0084 | [0.9994, 1.0189] | 9.5500 | 10/0/6 | 8/6 | 0.9885 · `public_cycles_1l2c_p8_direct` | 11.8000 · `public_cycles_2l1c_p16_direct` |
| tight/compact | 0.9951 | [0.9882, 0.9992] | -5.0250 | 5/0/11 | 5/8 | 0.9585 · `public_cycles_1l2c_p16_middle` | 91.9500 · `public_cycles_1l2c_p16_middle` |
| capacity/select | 0.9972 | [0.9906, 1.0325] | -2.0250 | 7/0/9 | 3/3 | 0.9597 · `public_cycles_1l2c_p16_direct` | 80.0000 · `public_cycles_1l2c_p16_direct` |
| fast/select | 1.0001 | [0.9922, 1.0084] | 2.7500 | 8/0/8 | 7/7 | 0.9497 · `public_cycles_2l1c_p16_middle` | 103.1500 · `public_cycles_2l1c_p16_middle` |
| compact/select | 1.0027 | [0.9959, 1.0042] | 1.6750 | 9/0/7 | 9/5 | 0.9678 · `public_cycles_1l3c_p8_middle` | 39.8000 · `public_cycles_1l3c_p8_middle` |
| tight/select | 0.9906 | [0.9836, 1.0095] | -8.7250 | 5/0/11 | 5/5 | 0.9196 · `public_cycles_2l1c_p16_middle` | 169.8000 · `public_cycles_2l1c_p16_middle` |

### 本机 MSVC · pypsa

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.5854 | [1.4240, 1.7332] | 975.3250 | 16/0/0 | 0/0 | 1.2292 · `public_pypsa_n002_p16_direct` | — |
| tight/fast | 0.9879 | [0.9761, 0.9925] | -27.1750 | 2/0/14 | 6/6 | 0.9170 · `public_pypsa_n012_p8_middle` | 166.6500 · `public_pypsa_n012_p8_middle` |
| fast/compact | 1.0064 | [1.0011, 1.0145] | 12.2000 | 11/0/5 | 9/8 | 0.9596 · `public_pypsa_n032_p16_middle` | 377.5000 · `public_pypsa_n032_p16_middle` |
| tight/compact | 0.9984 | [0.9895, 1.0031] | -1.2250 | 8/0/8 | 7/5 | 0.9745 · `public_pypsa_n032_p8_direct` | 97.7500 · `public_pypsa_n032_p16_middle` |
| capacity/select | 0.9970 | [0.9944, 0.9976] | -5.2000 | 8/0/8 | 6/8 | 0.9604 · `public_pypsa_n012_p16_direct` | 240.8500 · `public_pypsa_n032_p16_direct` |
| fast/select | 1.0215 | [1.0189, 1.0247] | 31.4250 | 13/0/3 | 5/7 | 0.9739 · `public_pypsa_n012_p16_direct` | 105.5000 · `public_pypsa_n012_p16_direct` |
| compact/select | 1.0119 | [1.0009, 1.0202] | 14.6750 | 11/0/5 | 9/6 | 0.9638 · `public_pypsa_n032_p16_middle` | 320.4500 · `public_pypsa_n032_p16_middle` |
| tight/select | 1.0009 | [0.9973, 1.0082] | -1.0750 | 8/0/8 | 5/5 | 0.9667 · `public_pypsa_n004_p8_middle` | 91.3500 · `public_pypsa_n032_p8_middle` |

## GitHub Actions ARM

[工作量](../examples/extension/results/arm/work.csv) · [逐例](../examples/extension/results/arm/cases.csv) · [全部统计量](../examples/extension/results/arm/summary.csv)

| 层 | 试排 full → capacity → tight | 新增 | 保留 | 漏过 | 扫描 fast → compact → select | 查询 tight → fast → compact → select | 试排跳 tight → fast → select |
|---|---:|---:|---:|---:|---:|---:|---:|
| join | 268,800 → 70,732 → 69,800 | 2917 | 839 | 2078 | 329,120 → 12,152 → 2,439 | 279,354 → 796,557 → 315,978 → 287,865 | 837,942 → 747,466 → 796,437 |
| join_p8 | 38,400 → 11,736 → 11,464 | 241 | 74 | 167 | 46,240 → 2,370 → 613 | 26,723 → 103,000 → 32,030 → 28,242 | 118,999 → 110,574 → 114,434 |
| join_p16 | 76,800 → 21,867 → 21,500 | 676 | 178 | 498 | 103,590 → 3,165 → 507 | 76,875 → 240,071 → 86,579 → 79,125 | 246,978 → 228,815 → 237,535 |
| join_p32 | 153,600 → 37,129 → 36,836 | 2000 | 587 | 1413 | 179,290 → 6,617 → 1,319 | 175,756 → 453,486 → 197,369 → 180,498 | 471,965 → 408,077 → 444,468 |
| small | 9,600 → 3,467 → 3,443 | 40 | 9 | 31 | 7,870 → 279 → 36 | 5,386 → 18,716 → 6,076 → 5,537 | 23,030 → 21,921 → 22,625 |
| large | 72,000 → 20,462 → 19,651 | 517 | 177 | 340 | 172,072 → 7,045 → 1,335 | 69,027 → 397,630 → 84,894 → 74,736 | 439,380 → 413,853 → 427,431 |
| public | 57,072 → 6,306 → 6,306 | 0 | 0 | 0 | 3,070 → 301 → 0 | 3,227 → 7,098 → 3,578 → 3,270 | 23,860 → 23,860 → 23,860 |
| cycles | 25,680 → 2,778 → 2,778 | 0 | 0 | 0 | 1,222 → 32 → 0 | 1,066 → 2,674 → 1,117 → 1,085 | 7,028 → 7,028 → 7,028 |
| pypsa | 31,392 → 3,528 → 3,528 | 0 | 0 | 0 | 1,848 → 269 → 0 | 2,161 → 4,424 → 2,461 → 2,185 | 16,832 → 16,832 → 16,832 |

### GitHub Actions ARM · join

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.0462 | [1.0279, 1.0670] | 71.9840 | 114/0/30 | 11/4 | 0.9436 · `join_100_k8_s880133_p8_last_burst_mixed_blocked_d0` | 173.0345 · `join_100_k16_s880146_p16_middle_spread_mixed_blocked_d0` |
| tight/fast | 0.9349 | [0.9206, 0.9512] | -117.1677 | 8/0/136 | 4/0 | 0.8183 · `join_100_k32_s880111_p8_middle_burst_mixed_blocked_d0` | 2808.5360 · `join_100_k32_s880143_p32_middle_burst_mixed_blocked_d0` |
| fast/compact | 1.0563 | [1.0411, 1.0760] | 111.1633 | 144/0/0 | 3/1 | 1.0037 · `join_100_k4_s880136_p32_last_spread_mixed_blocked_d0` | — |
| tight/compact | 0.9878 | [0.9845, 0.9904] | -21.2200 | 27/0/117 | 36/5 | 0.9520 · `join_100_k8_s880109_p8_middle_burst_mixed_blocked_d0` | 630.1285 · `join_100_k32_s880127_p32_middle_burst_mixed_blocked_d0` |
| capacity/select | 0.9949 | [0.9936, 0.9964] | -7.0810 | 43/0/101 | 69/10 | 0.9824 · `join_100_k16_s880110_p8_middle_burst_mixed_blocked_d0` | 187.2185 · `join_100_k32_s880127_p32_middle_burst_mixed_blocked_d0` |
| fast/select | 1.0659 | [1.0488, 1.0920] | 128.7635 | 138/0/6 | 3/1 | 0.9498 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` | 595.7250 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` |
| compact/select | 1.0113 | [1.0096, 1.0151] | 22.5557 | 123/0/21 | 41/5 | 0.9261 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` | 881.1215 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` |
| tight/select | 0.9978 | [0.9968, 0.9987] | -3.3325 | 52/0/92 | 102/32 | 0.9806 · `join_100_k16_s880126_p8_middle_burst_mixed_blocked_d0` | 203.2190 · `join_100_k32_s880115_p32_middle_spread_mixed_blocked_d0` |

### GitHub Actions ARM · join_p8

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.0560 | [1.0412, 1.1000] | 61.4655 | 41/0/7 | 2/0 | 0.9436 · `join_100_k8_s880133_p8_last_burst_mixed_blocked_d0` | 72.0685 · `join_100_k16_s880130_p8_middle_spread_mixed_blocked_d0` |
| tight/fast | 0.9031 | [0.8876, 0.9283] | -120.0673 | 0/0/48 | 0/0 | 0.8183 · `join_100_k32_s880111_p8_middle_burst_mixed_blocked_d0` | 770.1575 · `join_100_k32_s880111_p8_middle_burst_mixed_blocked_d0` |
| fast/compact | 1.0819 | [1.0573, 1.0993] | 93.8850 | 48/0/0 | 0/0 | 1.0176 · `join_100_k4_s880116_p8_last_burst_mixed_blocked_d0` | — |
| tight/compact | 0.9817 | [0.9758, 0.9864] | -16.3300 | 3/0/45 | 16/3 | 0.9520 · `join_100_k8_s880109_p8_middle_burst_mixed_blocked_d0` | 95.5560 · `join_100_k32_s880111_p8_middle_burst_mixed_blocked_d0` |
| capacity/select | 0.9940 | [0.9912, 0.9995] | -4.2512 | 16/0/32 | 32/5 | 0.9824 · `join_100_k16_s880110_p8_middle_burst_mixed_blocked_d0` | 52.9670 · `join_100_k32_s880111_p8_middle_burst_mixed_blocked_d0` |
| fast/select | 1.1070 | [1.0759, 1.1163] | 112.7120 | 48/0/0 | 0/0 | 1.0331 · `join_100_k4_s880132_p8_last_burst_mixed_blocked_d0` | — |
| compact/select | 1.0164 | [1.0130, 1.0174] | 14.4740 | 45/0/3 | 21/3 | 0.9856 · `join_100_k32_s880123_p8_last_spread_mixed_blocked_d0` | 26.0010 · `join_100_k32_s880123_p8_last_spread_mixed_blocked_d0` |
| tight/select | 0.9950 | [0.9936, 0.9983] | -3.1328 | 14/0/34 | 39/11 | 0.9806 · `join_100_k16_s880126_p8_middle_burst_mixed_blocked_d0` | 48.2035 · `join_100_k32_s880111_p8_middle_burst_mixed_blocked_d0` |

### GitHub Actions ARM · join_p16

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.0531 | [1.0277, 1.0931] | 108.5182 | 40/0/8 | 5/1 | 0.9498 · `join_100_k8_s880129_p16_middle_spread_mixed_blocked_d0` | 173.0345 · `join_100_k16_s880146_p16_middle_spread_mixed_blocked_d0` |
| tight/fast | 0.9412 | [0.9199, 0.9596] | -146.5652 | 0/0/48 | 0/0 | 0.8319 · `join_100_k32_s880115_p16_middle_spread_mixed_blocked_d0` | 1572.3380 · `join_100_k32_s880115_p16_middle_spread_mixed_blocked_d0` |
| fast/compact | 1.0613 | [1.0362, 1.0741] | 136.4952 | 48/0/0 | 0/0 | 1.0087 · `join_100_k4_s880132_p16_last_burst_mixed_blocked_d0` | — |
| tight/compact | 0.9875 | [0.9833, 0.9904] | -29.1735 | 8/0/40 | 13/2 | 0.9659 · `join_100_k8_s880145_p16_middle_spread_mixed_blocked_d0` | 244.6325 · `join_100_k32_s880127_p16_middle_burst_mixed_blocked_d0` |
| capacity/select | 0.9959 | [0.9943, 0.9992] | -6.4560 | 17/0/31 | 25/4 | 0.9832 · `join_100_k32_s880127_p16_middle_burst_mixed_blocked_d0` | 129.1750 · `join_100_k32_s880127_p16_middle_burst_mixed_blocked_d0` |
| fast/select | 1.0629 | [1.0448, 1.0894] | 164.4952 | 48/0/0 | 0/0 | 1.0193 · `join_100_k4_s880144_p16_middle_spread_mixed_blocked_d0` | — |
| compact/select | 1.0111 | [1.0093, 1.0176] | 26.3095 | 42/0/6 | 13/0 | 0.9722 · `join_100_k32_s880135_p16_last_burst_mixed_blocked_d0` | 125.0330 · `join_100_k32_s880135_p16_last_burst_mixed_blocked_d0` |
| tight/select | 0.9987 | [0.9968, 1.0003] | -3.0187 | 19/0/29 | 35/10 | 0.9879 · `join_100_k16_s880122_p16_last_spread_mixed_blocked_d0` | 76.7955 · `join_100_k32_s880127_p16_middle_burst_mixed_blocked_d0` |

### GitHub Actions ARM · join_p32

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.0210 | [1.0038, 1.0505] | 80.2545 | 33/0/15 | 4/3 | 0.9766 · `join_100_k8_s880125_p32_middle_burst_mixed_blocked_d0` | 122.9985 · `join_100_k8_s880125_p32_middle_burst_mixed_blocked_d0` |
| tight/fast | 0.9749 | [0.9467, 0.9848] | -95.9993 | 8/0/40 | 4/0 | 0.8682 · `join_100_k32_s880143_p32_middle_burst_mixed_blocked_d0` | 2808.5360 · `join_100_k32_s880143_p32_middle_burst_mixed_blocked_d0` |
| fast/compact | 1.0274 | [1.0186, 1.0473] | 198.2713 | 48/0/0 | 3/1 | 1.0037 · `join_100_k4_s880136_p32_last_spread_mixed_blocked_d0` | — |
| tight/compact | 0.9922 | [0.9897, 0.9977] | -24.6240 | 16/0/32 | 7/0 | 0.9658 · `join_100_k32_s880127_p32_middle_burst_mixed_blocked_d0` | 630.1285 · `join_100_k32_s880127_p32_middle_burst_mixed_blocked_d0` |
| capacity/select | 0.9949 | [0.9926, 0.9963] | -17.8760 | 10/0/38 | 12/1 | 0.9876 · `join_100_k8_s880141_p32_middle_burst_mixed_blocked_d0` | 187.2185 · `join_100_k32_s880127_p32_middle_burst_mixed_blocked_d0` |
| fast/select | 1.0290 | [1.0180, 1.0508] | 136.2622 | 42/0/6 | 3/1 | 0.9498 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` | 595.7250 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` |
| compact/select | 1.0075 | [1.0053, 1.0095] | 35.2625 | 36/0/12 | 7/2 | 0.9261 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` | 881.1215 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` |
| tight/select | 0.9986 | [0.9971, 1.0002] | -5.3720 | 19/0/29 | 28/11 | 0.9887 · `join_100_k32_s880115_p32_middle_spread_mixed_blocked_d0` | 203.2190 · `join_100_k32_s880115_p32_middle_spread_mixed_blocked_d0` |

### GitHub Actions ARM · small

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.0380 | [1.0059, 1.1337] | 13.5100 | 19/0/5 | 3/0 | 0.9517 · `join_50_k8_s880209_p8_middle_burst_mixed_blocked_d0` | 26.0440 · `join_50_k8_s880209_p8_middle_burst_mixed_blocked_d0` |
| tight/fast | 0.9549 | [0.9495, 0.9573] | -18.9145 | 0/0/24 | 9/2 | 0.8376 · `join_50_k16_s880210_p8_middle_burst_mixed_blocked_d0` | 301.0195 · `join_50_k32_s880207_p8_middle_spread_mixed_blocked_d0` |
| fast/compact | 1.0235 | [1.0211, 1.0442] | 9.5068 | 22/0/2 | 11/1 | 0.9972 · `join_50_k8_s880209_p8_direct_burst_mixed_blocked_d0` | 0.8360 · `join_50_k8_s880209_p8_direct_burst_mixed_blocked_d0` |
| tight/compact | 0.9852 | [0.9835, 0.9874] | -6.3662 | 2/0/22 | 16/2 | 0.9592 · `join_50_k16_s880210_p8_middle_burst_mixed_blocked_d0` | 38.6845 · `join_50_k32_s880207_p8_middle_spread_mixed_blocked_d0` |
| capacity/select | 0.9925 | [0.9888, 0.9936] | -2.6418 | 3/0/21 | 18/6 | 0.9801 · `join_50_k4_s880204_p8_middle_spread_mixed_blocked_d0` | 30.8410 · `join_50_k32_s880203_p8_middle_burst_mixed_blocked_d0` |
| fast/select | 1.0364 | [1.0339, 1.0481] | 13.4582 | 24/0/0 | 10/2 | 1.0023 · `join_50_k16_s880210_p8_direct_burst_mixed_blocked_d0` | — |
| compact/select | 1.0076 | [1.0029, 1.0162] | 2.4805 | 20/0/4 | 13/4 | 0.9903 · `join_50_k32_s880211_p8_middle_burst_mixed_blocked_d0` | 15.0260 · `join_50_k32_s880211_p8_middle_burst_mixed_blocked_d0` |
| tight/select | 0.9956 | [0.9898, 0.9990] | -2.2098 | 6/0/18 | 23/6 | 0.9755 · `join_50_k32_s880207_p8_direct_spread_mixed_blocked_d0` | 17.2640 · `join_50_k32_s880203_p8_middle_burst_mixed_blocked_d0` |

### GitHub Actions ARM · large

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.1249 | [1.0833, 1.1646] | 6073.8275 | 6/0/0 | 0/0 | 1.0818 · `join_1500_k16_s880302_p8_middle_spread_mixed_blocked_d0` | — |
| tight/fast | 0.8255 | [0.8198, 0.8312] | -9138.3345 | 0/0/6 | 0/0 | 0.8197 · `join_1500_k32_s880305_p8_middle_burst_mixed_blocked_d0` | 13798.0980 · `join_1500_k32_s880305_p8_middle_burst_mixed_blocked_d0` |
| fast/compact | 1.1795 | [1.1673, 1.1882] | 8218.2607 | 6/0/0 | 0/0 | 1.1606 · `join_1500_k16_s880304_p8_middle_burst_mixed_blocked_d0` | — |
| tight/compact | 0.9708 | [0.9598, 0.9815] | -1098.3077 | 0/0/6 | 1/0 | 0.9574 · `join_1500_k16_s880304_p8_middle_burst_mixed_blocked_d0` | 1620.2730 · `join_1500_k32_s880305_p8_middle_burst_mixed_blocked_d0` |
| capacity/select | 0.9886 | [0.9774, 1.0023] | -550.3645 | 1/0/5 | 4/1 | 0.9737 · `join_1500_k16_s880300_p8_middle_burst_mixed_blocked_d0` | 845.3735 · `join_1500_k32_s880305_p8_middle_burst_mixed_blocked_d0` |
| fast/select | 1.1886 | [1.1814, 1.1923] | 8496.3127 | 6/0/0 | 0/0 | 1.1810 · `join_1500_k16_s880302_p8_middle_spread_mixed_blocked_d0` | — |
| compact/select | 1.0114 | [1.0053, 1.0218] | 387.9878 | 6/0/0 | 2/1 | 1.0036 · `join_1500_k32_s880301_p8_middle_burst_mixed_blocked_d0` | — |
| tight/select | 0.9806 | [0.9748, 0.9881] | -839.4565 | 0/0/6 | 3/0 | 0.9736 · `join_1500_k16_s880300_p8_middle_burst_mixed_blocked_d0` | 1478.7610 · `join_1500_k32_s880301_p8_middle_burst_mixed_blocked_d0` |

### GitHub Actions ARM · public

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.2983 | [1.2126, 1.3281] | 287.6550 | 32/0/0 | 0/0 | 1.0423 · `public_cycles_1l1c_p16_direct` | — |
| tight/fast | 0.9917 | [0.9884, 0.9938] | -5.8943 | 9/0/23 | 21/8 | 0.9380 · `public_pypsa_n004_p8_middle` | 476.1845 · `public_pypsa_n032_p16_middle` |
| fast/compact | 1.0055 | [1.0023, 1.0089] | 5.2923 | 26/0/6 | 23/7 | 0.9940 · `public_cycles_2l1c_p8_direct` | 5.3245 · `public_pypsa_n032_p16_direct` |
| tight/compact | 0.9967 | [0.9933, 0.9978] | -4.5403 | 3/0/29 | 30/10 | 0.9784 · `public_pypsa_n032_p16_direct` | 160.9255 · `public_pypsa_n032_p16_direct` |
| capacity/select | 0.9973 | [0.9954, 0.9989] | -2.3520 | 7/0/25 | 31/12 | 0.9890 · `public_pypsa_n032_p16_middle` | 102.6430 · `public_pypsa_n032_p16_middle` |
| fast/select | 1.0051 | [1.0035, 1.0077] | 7.7962 | 27/0/5 | 21/10 | 0.9984 · `public_cycles_1l2c_p16_direct` | 2.5840 · `public_cycles_1l2c_p16_direct` |
| compact/select | 1.0013 | [0.9996, 1.0033] | 1.0805 | 20/0/12 | 30/15 | 0.9960 · `public_pypsa_n012_p8_direct` | 6.2440 · `public_cycles_1l3c_p16_direct` |
| tight/select | 0.9981 | [0.9965, 1.0008] | -1.4812 | 12/0/20 | 32/18 | 0.9870 · `public_pypsa_n032_p16_direct` | 96.4535 · `public_pypsa_n032_p16_direct` |

### GitHub Actions ARM · cycles

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.1904 | [1.1869, 1.2203] | 138.6318 | 16/0/0 | 0/0 | 1.0423 · `public_cycles_1l1c_p16_direct` | — |
| tight/fast | 0.9921 | [0.9911, 0.9947] | -5.6320 | 5/0/11 | 9/5 | 0.9602 · `public_cycles_1l3c_p8_middle` | 45.5130 · `public_cycles_1l3c_p8_middle` |
| fast/compact | 1.0064 | [1.0043, 1.0104] | 5.3223 | 13/0/3 | 10/4 | 0.9940 · `public_cycles_2l1c_p8_direct` | 3.2750 · `public_cycles_2l1c_p8_direct` |
| tight/compact | 0.9974 | [0.9952, 0.9983] | -2.5655 | 2/0/14 | 16/5 | 0.9919 · `public_cycles_1l2c_p16_middle` | 13.9080 · `public_cycles_1l2c_p16_middle` |
| capacity/select | 0.9966 | [0.9945, 0.9978] | -2.8093 | 1/0/15 | 15/5 | 0.9917 · `public_cycles_1l1c_p16_middle` | 8.7890 · `public_cycles_1l3c_p16_direct` |
| fast/select | 1.0035 | [1.0027, 1.0069] | 3.0057 | 13/0/3 | 10/6 | 0.9984 · `public_cycles_1l2c_p16_direct` | 2.5840 · `public_cycles_1l2c_p16_direct` |
| compact/select | 1.0007 | [0.9985, 1.0014] | 0.2878 | 9/0/7 | 16/8 | 0.9962 · `public_cycles_1l1c_p8_direct` | 6.2440 · `public_cycles_1l3c_p16_direct` |
| tight/select | 0.9965 | [0.9955, 0.9988] | -3.3105 | 4/0/12 | 16/8 | 0.9934 · `public_cycles_1l2c_p8_direct` | 12.0820 · `public_cycles_1l3c_p16_middle` |

### GitHub Actions ARM · pypsa

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.3371 | [1.2514, 1.4466] | 467.0955 | 16/0/0 | 0/0 | 1.0893 · `public_pypsa_n002_p16_direct` | — |
| tight/fast | 0.9894 | [0.9845, 0.9928] | -6.2482 | 4/0/12 | 12/3 | 0.9380 · `public_pypsa_n004_p8_middle` | 476.1845 · `public_pypsa_n032_p16_middle` |
| fast/compact | 1.0038 | [1.0008, 1.0082] | 4.9223 | 13/0/3 | 13/3 | 0.9993 · `public_pypsa_n032_p16_direct` | 5.3245 · `public_pypsa_n032_p16_direct` |
| tight/compact | 0.9943 | [0.9921, 0.9965] | -6.7613 | 1/0/15 | 14/5 | 0.9784 · `public_pypsa_n032_p16_direct` | 160.9255 · `public_pypsa_n032_p16_direct` |
| capacity/select | 0.9985 | [0.9959, 1.0020] | -1.9705 | 6/0/10 | 16/7 | 0.9890 · `public_pypsa_n032_p16_middle` | 102.6430 · `public_pypsa_n032_p16_middle` |
| fast/select | 1.0077 | [1.0074, 1.0113] | 14.7470 | 14/0/2 | 11/4 | 0.9989 · `public_pypsa_n004_p8_direct` | 0.9725 · `public_pypsa_n012_p8_direct` |
| compact/select | 1.0027 | [0.9991, 1.0050] | 3.1923 | 11/0/5 | 14/7 | 0.9960 · `public_pypsa_n012_p8_direct` | 5.9350 · `public_pypsa_n012_p8_middle` |
| tight/select | 0.9999 | [0.9992, 1.0010] | -0.0995 | 8/0/8 | 16/10 | 0.9870 · `public_pypsa_n032_p16_direct` | 96.4535 · `public_pypsa_n032_p16_direct` |

## 本机 GCC

[工作量](../examples/extension/results/gcc/work.csv) · [逐例](../examples/extension/results/gcc/cases.csv) · [全部统计量](../examples/extension/results/gcc/summary.csv)

| 层 | 试排 full → capacity → tight | 新增 | 保留 | 漏过 | 扫描 fast → compact → select | 查询 tight → fast → compact → select | 试排跳 tight → fast → select |
|---|---:|---:|---:|---:|---:|---:|---:|
| join | 268,800 → 70,732 → 69,800 | 2917 | 839 | 2078 | 329,120 → 12,152 → 2,439 | 279,354 → 796,557 → 315,978 → 287,865 | 837,942 → 747,466 → 796,437 |
| join_p8 | 38,400 → 11,736 → 11,464 | 241 | 74 | 167 | 46,240 → 2,370 → 613 | 26,723 → 103,000 → 32,030 → 28,242 | 118,999 → 110,574 → 114,434 |
| join_p16 | 76,800 → 21,867 → 21,500 | 676 | 178 | 498 | 103,590 → 3,165 → 507 | 76,875 → 240,071 → 86,579 → 79,125 | 246,978 → 228,815 → 237,535 |
| join_p32 | 153,600 → 37,129 → 36,836 | 2000 | 587 | 1413 | 179,290 → 6,617 → 1,319 | 175,756 → 453,486 → 197,369 → 180,498 | 471,965 → 408,077 → 444,468 |
| small | 9,600 → 3,467 → 3,443 | 40 | 9 | 31 | 7,870 → 279 → 36 | 5,386 → 18,716 → 6,076 → 5,537 | 23,030 → 21,921 → 22,625 |
| large | 72,000 → 20,462 → 19,651 | 517 | 177 | 340 | 172,072 → 7,045 → 1,335 | 69,027 → 397,630 → 84,894 → 74,736 | 439,380 → 413,853 → 427,431 |
| public | 57,072 → 6,306 → 6,306 | 0 | 0 | 0 | 3,070 → 301 → 0 | 3,227 → 7,098 → 3,578 → 3,270 | 23,860 → 23,860 → 23,860 |
| cycles | 25,680 → 2,778 → 2,778 | 0 | 0 | 0 | 1,222 → 32 → 0 | 1,066 → 2,674 → 1,117 → 1,085 | 7,028 → 7,028 → 7,028 |
| pypsa | 31,392 → 3,528 → 3,528 | 0 | 0 | 0 | 1,848 → 269 → 0 | 2,161 → 4,424 → 2,461 → 2,185 | 16,832 → 16,832 → 16,832 |

### 本机 GCC · join

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.0156 | [0.9975, 1.0791] | 19.6187 | 87/0/57 | 16/16 | 0.8810 · `join_100_k8_s880133_p8_last_burst_mixed_blocked_d0` | 177.8815 · `join_100_k16_s880146_p16_middle_spread_mixed_blocked_d0` |
| tight/fast | 0.9194 | [0.8956, 0.9311] | -114.6835 | 9/0/135 | 11/5 | 0.7738 · `join_100_k32_s880111_p8_middle_burst_mixed_blocked_d0` | 1999.3100 · `join_100_k32_s880115_p32_middle_spread_mixed_blocked_d0` |
| fast/compact | 1.0821 | [1.0620, 1.0979] | 114.5743 | 136/0/8 | 12/15 | 0.9843 · `join_100_k4_s880116_p32_last_burst_mixed_blocked_d0` | 27.2605 · `join_100_k4_s880116_p32_last_burst_mixed_blocked_d0` |
| tight/compact | 0.9822 | [0.9799, 0.9879] | -22.1790 | 35/0/109 | 40/41 | 0.9281 · `join_100_k16_s880130_p8_middle_spread_mixed_blocked_d0` | 333.9185 · `join_100_k32_s880115_p32_middle_spread_mixed_blocked_d0` |
| capacity/select | 0.9939 | [0.9911, 0.9983] | -4.7118 | 53/0/91 | 50/53 | 0.9535 · `join_100_k16_s880130_p32_middle_spread_mixed_blocked_d0` | 273.2310 · `join_100_k32_s880147_p32_middle_spread_mixed_blocked_d0` |
| fast/select | 1.0822 | [1.0695, 1.1216] | 114.2900 | 137/0/7 | 8/6 | 0.9522 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` | 339.0425 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` |
| compact/select | 1.0150 | [1.0108, 1.0173] | 13.4823 | 108/0/36 | 44/46 | 0.9166 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` | 567.1310 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` |
| tight/select | 0.9965 | [0.9931, 0.9989] | -4.8092 | 54/0/90 | 51/60 | 0.9593 · `join_100_k16_s880110_p16_middle_burst_mixed_blocked_d0` | 228.1210 · `join_100_k32_s880127_p32_middle_burst_mixed_blocked_d0` |

### 本机 GCC · join_p8

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.0204 | [0.9813, 1.0733] | 9.2315 | 28/0/20 | 4/1 | 0.8810 · `join_100_k8_s880133_p8_last_burst_mixed_blocked_d0` | 67.0505 · `join_100_k8_s880133_p8_last_burst_mixed_blocked_d0` |
| tight/fast | 0.8841 | [0.8672, 0.8992] | -101.7057 | 0/0/48 | 0/0 | 0.7738 · `join_100_k32_s880111_p8_middle_burst_mixed_blocked_d0` | 741.4185 · `join_100_k32_s880111_p8_middle_burst_mixed_blocked_d0` |
| fast/compact | 1.1035 | [1.0857, 1.1201] | 88.1280 | 48/0/0 | 0/0 | 1.0333 · `join_100_k4_s880120_p8_last_spread_mixed_blocked_d0` | — |
| tight/compact | 0.9753 | [0.9664, 0.9802] | -17.6223 | 7/0/41 | 12/10 | 0.9281 · `join_100_k16_s880130_p8_middle_spread_mixed_blocked_d0` | 96.2970 · `join_100_k16_s880130_p8_middle_spread_mixed_blocked_d0` |
| capacity/select | 0.9936 | [0.9886, 0.9985] | -3.8455 | 14/0/34 | 22/17 | 0.9703 · `join_100_k8_s880109_p8_middle_burst_mixed_blocked_d0` | 37.6830 · `join_100_k32_s880139_p8_last_spread_mixed_blocked_d0` |
| fast/select | 1.1297 | [1.0963, 1.1546] | 104.0987 | 48/0/0 | 1/0 | 1.0221 · `join_100_k4_s880136_p8_last_spread_mixed_blocked_d0` | — |
| compact/select | 1.0199 | [1.0180, 1.0239] | 12.5440 | 43/0/5 | 15/13 | 0.9803 · `join_100_k32_s880127_p8_middle_burst_mixed_blocked_d0` | 48.6780 · `join_100_k32_s880127_p8_middle_burst_mixed_blocked_d0` |
| tight/select | 0.9908 | [0.9854, 0.9975] | -5.9210 | 11/0/37 | 18/22 | 0.9633 · `join_100_k16_s880126_p8_middle_burst_mixed_blocked_d0` | 43.8195 · `join_100_k16_s880130_p8_middle_spread_mixed_blocked_d0` |

### 本机 GCC · join_p16

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.0053 | [0.9875, 1.0768] | 10.3172 | 27/0/21 | 7/7 | 0.9222 · `join_100_k8_s880129_p16_middle_spread_mixed_blocked_d0` | 177.8815 · `join_100_k16_s880146_p16_middle_spread_mixed_blocked_d0` |
| tight/fast | 0.9223 | [0.8948, 0.9394] | -142.7615 | 0/0/48 | 3/1 | 0.7844 · `join_100_k32_s880115_p16_middle_spread_mixed_blocked_d0` | 1484.7355 · `join_100_k32_s880115_p16_middle_spread_mixed_blocked_d0` |
| fast/compact | 1.0740 | [1.0418, 1.0969] | 117.0140 | 46/0/2 | 4/5 | 0.9940 · `join_100_k4_s880128_p16_middle_spread_mixed_blocked_d0` | 5.5695 · `join_100_k4_s880128_p16_middle_spread_mixed_blocked_d0` |
| tight/compact | 0.9816 | [0.9692, 0.9887] | -30.0685 | 9/0/39 | 10/13 | 0.9428 · `join_100_k8_s880109_p16_middle_burst_mixed_blocked_d0` | 215.8190 · `join_100_k32_s880127_p16_middle_burst_mixed_blocked_d0` |
| capacity/select | 0.9955 | [0.9899, 1.0026] | -7.8803 | 19/0/29 | 14/18 | 0.9550 · `join_100_k32_s880127_p16_middle_burst_mixed_blocked_d0` | 245.8155 · `join_100_k32_s880127_p16_middle_burst_mixed_blocked_d0` |
| fast/select | 1.0782 | [1.0636, 1.1202] | 129.2043 | 48/0/0 | 1/0 | 1.0149 · `join_100_k4_s880116_p16_last_burst_mixed_blocked_d0` | — |
| compact/select | 1.0154 | [1.0104, 1.0210] | 21.1280 | 39/0/9 | 14/14 | 0.9768 · `join_100_k32_s880143_p16_middle_burst_mixed_blocked_d0` | 133.6035 · `join_100_k32_s880143_p16_middle_burst_mixed_blocked_d0` |
| tight/select | 0.9969 | [0.9934, 1.0044] | -4.1500 | 19/0/29 | 18/21 | 0.9593 · `join_100_k16_s880110_p16_middle_burst_mixed_blocked_d0` | 101.3845 · `join_100_k16_s880110_p16_middle_burst_mixed_blocked_d0` |

### 本机 GCC · join_p32

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.0169 | [1.0042, 1.1029] | 49.1120 | 32/0/16 | 5/8 | 0.9392 · `join_100_k4_s880108_p32_middle_burst_mixed_blocked_d0` | 142.2755 · `join_100_k8_s880125_p32_middle_burst_mixed_blocked_d0` |
| tight/fast | 0.9588 | [0.9446, 0.9747] | -104.2450 | 9/0/39 | 8/4 | 0.8542 · `join_100_k32_s880115_p32_middle_spread_mixed_blocked_d0` | 1999.3100 · `join_100_k32_s880115_p32_middle_spread_mixed_blocked_d0` |
| fast/compact | 1.0596 | [1.0304, 1.0828] | 242.7272 | 42/0/6 | 8/10 | 0.9843 · `join_100_k4_s880116_p32_last_burst_mixed_blocked_d0` | 27.2605 · `join_100_k4_s880116_p32_last_burst_mixed_blocked_d0` |
| tight/compact | 0.9947 | [0.9852, 1.0017] | -22.7362 | 19/0/29 | 18/18 | 0.9494 · `join_100_k16_s880142_p32_middle_burst_mixed_blocked_d0` | 333.9185 · `join_100_k32_s880115_p32_middle_spread_mixed_blocked_d0` |
| capacity/select | 0.9945 | [0.9887, 1.0028] | -15.2043 | 20/0/28 | 14/18 | 0.9535 · `join_100_k16_s880130_p32_middle_spread_mixed_blocked_d0` | 273.2310 · `join_100_k32_s880147_p32_middle_spread_mixed_blocked_d0` |
| fast/select | 1.0530 | [1.0313, 1.0696] | 132.9760 | 41/0/7 | 6/6 | 0.9522 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` | 339.0425 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` |
| compact/select | 1.0009 | [0.9960, 1.0083] | 4.5125 | 26/0/22 | 15/19 | 0.9166 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` | 567.1310 · `join_100_k32_s880123_p32_last_spread_mixed_blocked_d0` |
| tight/select | 0.9997 | [0.9926, 1.0070] | -0.8405 | 24/0/24 | 15/17 | 0.9656 · `join_100_k8_s880145_p32_middle_spread_mixed_blocked_d0` | 228.1210 · `join_100_k32_s880127_p32_middle_burst_mixed_blocked_d0` |

### 本机 GCC · small

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 0.9966 | [0.9741, 1.1340] | -1.0955 | 11/0/13 | 5/1 | 0.8934 · `join_50_k8_s880209_p8_middle_burst_mixed_blocked_d0` | 41.2050 · `join_50_k8_s880209_p8_middle_burst_mixed_blocked_d0` |
| tight/fast | 0.9389 | [0.9257, 0.9476] | -17.4163 | 3/0/21 | 2/5 | 0.7976 · `join_50_k32_s880207_p8_middle_spread_mixed_blocked_d0` | 287.7665 · `join_50_k32_s880207_p8_middle_spread_mixed_blocked_d0` |
| fast/compact | 1.0393 | [1.0263, 1.0648] | 8.7715 | 20/0/4 | 7/6 | 0.9871 · `join_50_k16_s880202_p8_direct_burst_mixed_blocked_d0` | 3.1805 · `join_50_k16_s880202_p8_direct_burst_mixed_blocked_d0` |
| tight/compact | 0.9784 | [0.9728, 0.9879] | -6.6703 | 2/0/22 | 8/9 | 0.9515 · `join_50_k8_s880209_p8_middle_burst_mixed_blocked_d0` | 45.9995 · `join_50_k32_s880207_p8_middle_spread_mixed_blocked_d0` |
| capacity/select | 0.9940 | [0.9878, 0.9967] | -2.2868 | 7/0/17 | 15/8 | 0.9685 · `join_50_k32_s880207_p8_direct_spread_mixed_blocked_d0` | 22.5385 · `join_50_k32_s880203_p8_middle_burst_mixed_blocked_d0` |
| fast/select | 1.0627 | [1.0575, 1.0773] | 16.3265 | 22/0/2 | 5/3 | 0.9963 · `join_50_k32_s880203_p8_direct_burst_mixed_blocked_d0` | 1.4230 · `join_50_k32_s880203_p8_direct_burst_mixed_blocked_d0` |
| compact/select | 1.0049 | [0.9959, 1.0222] | 2.2243 | 14/0/10 | 11/11 | 0.9724 · `join_50_k32_s880211_p8_middle_burst_mixed_blocked_d0` | 32.2515 · `join_50_k32_s880211_p8_middle_burst_mixed_blocked_d0` |
| tight/select | 0.9989 | [0.9878, 1.0034] | -0.1893 | 12/0/12 | 15/11 | 0.9452 · `join_50_k32_s880211_p8_direct_burst_mixed_blocked_d0` | 29.6230 · `join_50_k32_s880211_p8_middle_burst_mixed_blocked_d0` |

### 本机 GCC · large

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.1496 | [1.0851, 1.2335] | 5084.3650 | 6/0/0 | 0/0 | 1.0761 · `join_1500_k16_s880300_p8_middle_burst_mixed_blocked_d0` | — |
| tight/fast | 0.8039 | [0.7944, 0.8072] | -7350.4670 | 0/0/6 | 0/0 | 0.7917 · `join_1500_k16_s880300_p8_middle_burst_mixed_blocked_d0` | 10609.9290 · `join_1500_k32_s880305_p8_middle_burst_mixed_blocked_d0` |
| fast/compact | 1.2325 | [1.2134, 1.2468] | 7009.9440 | 6/0/0 | 0/0 | 1.2096 · `join_1500_k16_s880302_p8_middle_spread_mixed_blocked_d0` | — |
| tight/compact | 0.9872 | [0.9754, 1.0014] | -275.4907 | 2/0/4 | 4/2 | 0.9734 · `join_1500_k16_s880300_p8_middle_burst_mixed_blocked_d0` | 915.5275 · `join_1500_k32_s880301_p8_middle_burst_mixed_blocked_d0` |
| capacity/select | 0.9909 | [0.9811, 1.0209] | -186.1858 | 2/0/4 | 2/3 | 0.9806 · `join_1500_k16_s880300_p8_middle_burst_mixed_blocked_d0` | 355.7845 · `join_1500_k16_s880300_p8_middle_burst_mixed_blocked_d0` |
| fast/select | 1.2472 | [1.2372, 1.2559] | 7459.1800 | 6/0/0 | 0/0 | 1.2344 · `join_1500_k16_s880300_p8_middle_burst_mixed_blocked_d0` | — |
| compact/select | 1.0122 | [1.0020, 1.0181] | 226.8148 | 6/0/0 | 1/1 | 1.0013 · `join_1500_k32_s880303_p8_middle_spread_mixed_blocked_d0` | — |
| tight/select | 0.9947 | [0.9835, 0.9998] | -130.3610 | 1/0/5 | 4/3 | 0.9808 · `join_1500_k16_s880302_p8_middle_spread_mixed_blocked_d0` | 366.9385 · `join_1500_k16_s880302_p8_middle_spread_mixed_blocked_d0` |

### 本机 GCC · public

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.2754 | [1.1898, 1.2918] | 164.5888 | 32/0/0 | 0/1 | 1.0082 · `public_cycles_2l1c_p16_direct` | — |
| tight/fast | 0.9846 | [0.9767, 0.9954] | -13.1825 | 10/0/22 | 13/11 | 0.9166 · `public_pypsa_n004_p8_middle` | 407.7985 · `public_pypsa_n032_p16_middle` |
| fast/compact | 1.0107 | [1.0048, 1.0159] | 6.3143 | 22/0/10 | 12/11 | 0.9743 · `public_cycles_1l1c_p8_direct` | 61.6350 · `public_pypsa_n032_p16_direct` |
| tight/compact | 0.9942 | [0.9927, 1.0018] | -2.7690 | 13/0/19 | 18/13 | 0.9475 · `public_pypsa_n032_p16_direct` | 239.6035 · `public_pypsa_n032_p16_direct` |
| capacity/select | 0.9975 | [0.9945, 1.0012] | -2.2938 | 12/0/20 | 22/11 | 0.9729 · `public_cycles_1l1c_p16_direct` | 130.9210 · `public_pypsa_n032_p16_middle` |
| fast/select | 1.0125 | [1.0078, 1.0246] | 9.7495 | 24/0/8 | 12/15 | 0.9773 · `public_cycles_1l2c_p8_middle` | 12.0390 · `public_pypsa_n032_p8_middle` |
| compact/select | 1.0003 | [0.9838, 1.0034] | -0.3132 | 16/0/16 | 12/14 | 0.9544 · `public_pypsa_n012_p8_direct` | 55.5830 · `public_pypsa_n012_p16_middle` |
| tight/select | 1.0001 | [0.9944, 1.0021] | -0.3892 | 16/0/16 | 17/18 | 0.9693 · `public_cycles_2l1c_p16_direct` | 38.7020 · `public_pypsa_n032_p16_direct` |

### 本机 GCC · cycles

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.1781 | [1.1636, 1.1935] | 75.9603 | 16/0/0 | 0/1 | 1.0082 · `public_cycles_2l1c_p16_direct` | — |
| tight/fast | 0.9864 | [0.9688, 0.9997] | -7.3395 | 6/0/10 | 7/6 | 0.9659 · `public_cycles_2l1c_p8_middle` | 25.4850 · `public_cycles_2l1c_p16_middle` |
| fast/compact | 1.0157 | [1.0053, 1.0234] | 9.1327 | 10/0/6 | 5/3 | 0.9743 · `public_cycles_1l1c_p8_direct` | 28.9695 · `public_cycles_2l1c_p16_direct` |
| tight/compact | 0.9942 | [0.9927, 1.0039] | -2.7690 | 6/0/10 | 9/8 | 0.9650 · `public_cycles_1l1c_p8_middle` | 18.6815 · `public_cycles_1l3c_p8_direct` |
| capacity/select | 0.9972 | [0.9951, 0.9979] | -3.2665 | 3/0/13 | 11/9 | 0.9729 · `public_cycles_1l1c_p16_direct` | 26.0225 · `public_cycles_2l1c_p16_direct` |
| fast/select | 1.0091 | [1.0035, 1.0189] | 8.2185 | 12/0/4 | 5/8 | 0.9773 · `public_cycles_1l2c_p8_middle` | 10.7815 · `public_cycles_1l2c_p8_middle` |
| compact/select | 1.0033 | [1.0020, 1.0049] | 2.4855 | 11/0/5 | 7/6 | 0.9604 · `public_cycles_1l1c_p8_direct` | 22.4415 · `public_cycles_2l1c_p16_direct` |
| tight/select | 0.9996 | [0.9901, 1.0040] | -0.1955 | 8/0/8 | 9/7 | 0.9693 · `public_cycles_2l1c_p16_direct` | 33.5190 · `public_cycles_2l1c_p16_direct` |

### 本机 GCC · pypsa

| A/B | R | 95% 区间 | Δ μs | 快/平/慢 | 翻转 | 最小 R · 配置 | 最大多耗 μs · 配置 |
|---|---:|---:|---:|---:|---:|---:|---:|
| full/capacity | 1.2921 | [1.2065, 1.4448] | 269.5655 | 16/0/0 | 0/0 | 1.0763 · `public_pypsa_n004_p16_direct` | — |
| tight/fast | 0.9813 | [0.9802, 0.9844] | -20.9685 | 4/0/12 | 6/5 | 0.9166 · `public_pypsa_n004_p8_middle` | 407.7985 · `public_pypsa_n032_p16_middle` |
| fast/compact | 1.0061 | [1.0034, 1.0143] | 4.9985 | 12/0/4 | 7/8 | 0.9849 · `public_pypsa_n004_p16_direct` | 61.6350 · `public_pypsa_n032_p16_direct` |
| tight/compact | 0.9956 | [0.9954, 0.9965] | -2.9840 | 7/0/9 | 9/5 | 0.9475 · `public_pypsa_n032_p16_direct` | 239.6035 · `public_pypsa_n032_p16_direct` |
| capacity/select | 1.0012 | [0.9942, 1.0036] | 1.0445 | 9/0/7 | 11/2 | 0.9763 · `public_pypsa_n032_p16_middle` | 130.9210 · `public_pypsa_n032_p16_middle` |
| fast/select | 1.0157 | [1.0125, 1.0341] | 13.7607 | 12/0/4 | 7/7 | 0.9895 · `public_pypsa_n004_p16_direct` | 12.0390 · `public_pypsa_n032_p8_middle` |
| compact/select | 0.9949 | [0.9711, 1.0019] | -7.1350 | 5/0/11 | 5/8 | 0.9544 · `public_pypsa_n012_p8_direct` | 55.5830 · `public_pypsa_n012_p16_middle` |
| tight/select | 1.0004 | [0.9989, 1.0061] | -0.3892 | 8/0/8 | 8/11 | 0.9791 · `public_pypsa_n004_p8_direct` | 38.7020 · `public_pypsa_n032_p16_direct` |
