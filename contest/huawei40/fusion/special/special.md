# 专项交互回归

每个用例单独启动 Linux 进程。输入由本目录的 special.py 生成。C++ 交互判题器及 run.py 取自比赛工作树 contest/huawei40，参考提交 dc90a41。所有计时均限选手进程，记录 wait4 的用户态、内核态 CPU 秒数及 ru_maxrss 峰值 KiB。主测使用真实双管道逐轮同步，结束后以独立 Python 区间扫描器复查所有提交及 V 的三个分项、每卡显存峰值和最大并发。--timeout 是检测挂起用的墙钟上限，超过 1 秒 CPU 的记录在 over_1s 字段标记。即使输出合规，也不能将超时视为比赛通过。

## 复现

在 Linux 上进入本目录。脚本需要开启 Python 断言，C++17 和 Python 3.10 以上即可。示例中的评测代码与三个源文件互相独立。原程序路径、候选程序路径与判题器目录可替换。每次执行提供新的输出文件名，另存同名的 .batches.csv。输出的 V 越低越好。base 是本地逐字基线，safe 为避免空等的基线，score 只使用前者。若逐字版本无法在上限内完成，base 和 score 留空。

```sh
contest=/mnt/f/HCDS-huawei40/contest/huawei40
g++ -std=c++17 -O2 "$contest"/src/{local,judge,problem,baseline}.cpp -o judge
g++ -std=c++17 -O2 /mnt/f/Downloads/Solution_optimized.cpp -o optimized
g++ -std=c++17 -O2 /path/to/Solution.cpp -o candidate
python3 -B test_special.py
python3 -B special.py --contest "$contest" --judge judge --solver opt=./optimized --solver new=./candidate --suite ABCDEFXI --profile --out matched.csv
python3 -B special.py --contest "$contest" --judge judge --solver new=./candidate --suite I --single-cpu --repeats 3 --out samecpu.csv
python3 -B summarize.py matched.csv samecpu.csv
```

--suite ALL 表示 ABCDEFX。I 因 50 万次往返额外单列。--filter 接受针对用例标签的正则表达式。--solver 可多次指定 name=path，--repeats 指定重复次数。E 需要额外编译一个让搜索预算为零的版本，用 --solver 提供其路径。程序本身不读测试标签。若同时使用上级 bench 的缓存锁，脚本将在其存在时串行获取该锁。禁止嵌套调用指向同一文件的 flock。

## 用例与读数

|组别|数量|内容|
|---|---:|---|
|A|12|种子 15937–15942，每组原图和放大 250 倍副本。只乘显存和边大小，保持槽数、到达、拓扑、时长相同。比较逐对成本比和完整输出哈希。|
|B|2|在线与最后一批后的复制释放。copy.in 是在线版的稀疏输入，删除最后一批并把 N 改为 2 得到离线版。|
|C|2|种子 66017。1,065 个前置链含 21,301 个节点。最后到达 21 个图、417 个节点。前后两例共用末批和卡容量，检查 remaining 及 V_last_group。|
|D|1|种子 33547。48 批内容完全相同，每批 20 个图、320 个节点。间隔比一批的全部时长之和多 5。逐批断言已在下一批到达前完成。|
|E|2|种子 73847。264 个请求、4,752 节点，同组图分别每 20 步到达 12 个和一次性到达。检查预算耗尽后的合法性及跨卡数。|
|F|9|种子为 27809 加中心节点数。2,999/3,000/3,001，4,999/5,000/5,001，11,999/12,000/12,001。每组三例固定其余节点、同卡容量，只改变最后一个图的末节点个数。|
|X|5|种子 37783。2,000 请求与 32,000 节点混合，64 卡 × 128 槽和 500 节点宽树，500 节点长链，1,000 边汇合图和容量 1000/100/10/1，以及单卡单槽、时间上限 4,000,000 且 V 超过有符号 32 位的链。|
|I|1|第二个请求在第 500,000 步到达。--single-cpu 另测双方绑定同一逻辑核，仅判题器设置亲和性。|

B 中请求 1 的入口在第 1 步占卡 1 的 40 单位。第 2 步将 1 单位张量复制至卡 2。此时卡 1 的峰值仍为 40，不能放下还需 61 单位的请求 2。第 3 步卡 1 的剩余容量升至 61，可立即启动请求 2。沿用这一前缀时，提前后的在线 V 为 310、末批 V 为 307，原版的请求 2 等到第 101 步，成本分别为 506 和 503。允许更改最初放置时可能得到更好成本，不能仅以输出逐字相同验收。test_special.py 对这个固定前缀验证跨卡复制当步误用空间、错误依赖、重复调度等无效答案会被拒绝。

C 与 D 的相对成本以本批的到达作为时间原点，取本批总延迟、本批最长完成延迟、本批最大首启延迟三者之和，便于隔离历史。整例 V 仍使用实际时钟。remaining 是最后到达轮之前还没有提交的节点数。D 的 judge 为主测，profile 是另起一个 Python 同步驱动的诊断进程，使用子进程 CPU 时钟在相邻批次开始时采样，单位微秒，包括期间空轮的开销。最后一批有独立离线搜索，不与前 47 批比较，不记录其 CPU。两次运行的逐批成本均单独保留。

A 的输出哈希受基于 CPU 时间的搜索轮数影响。在时间敏感的候选中，应以重复运行的成本分布、相同搜索预算耗尽时的对照共同判断量纲稳定性。sum D、max C、max F 分别对应 CSV 中 D、C、F。
