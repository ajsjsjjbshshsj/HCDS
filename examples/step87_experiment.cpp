#include "step87_cases.h"
#include "step87_replay.h"
#include "step86_study.h"

namespace step87 {
using namespace step86;
namespace fs = std::filesystem;

constexpr std::array<Pair, 18> contrasts{{
    {Full,Capacity}, {Full,Fast}, {Full,Multi}, {Lower,Capacity}, {Lower,Fast}, {Lower,Multi},
    {Capacity,Fast}, {Capacity,Multi}, {Slot,Fast}, {Tight,Fast}, {Tight,Packed}, {Packed,Fast},
    {Single,Multi}, {Single,Relax}, {Fast,Multi}, {Pressure,Multi}, {Predict,Multi}, {Shadow,Multi}
}};

std::ofstream create(const fs::path& path) {
    std::ofstream f;
    f.exceptions(std::ios::failbit | std::ios::badbit);
    f.open(path,std::ios::binary);
    f << std::setprecision(std::numeric_limits<double>::max_digits10);
    return f;
}

// 仅导出输入。这个路径不能构造调度器、重放器或根据结果丢弃基础图。
void catalog(const fs::path& dir, const std::vector<Input>& inputs) {
    auto graph = create(dir/"dag.txt");
    Csv rows(dir/"design.csv","case,group,family,seed,arrival,degree,topology,primary,tasks,"
             "edges,processors,work_mi,bytes,target,actual,speed,layout,latency");
    for (const auto& x : inputs) {
        serialize(graph,x.c);
        double work = 0, bytes = 0;
        std::size_t edges = 0;
        for (const auto& t : x.c.dag.tasks()) {
            work += t.workload_mi;
            for (const auto& e : x.c.dag.adjacency()[t.id]) {
                ++edges;
                bytes += e.data_size_bytes;
            }
        }
        rows.row(x.c.name,x.group,x.family,x.seed,x.arrival,x.degree,x.topology,x.primary,
                 x.c.dag.tasks().size(),edges,x.c.ps.size(),work,bytes,x.target,x.actual,
                 x.speed,x.layout,x.latency);
    }
    rows.file.close();
    graph.close();
}

void audit(const fs::path& dir, const std::vector<Input>& inputs, std::string& current) {
    Evidence out(dir);
    auto traces = create(dir/"replay.txt");
    Csv extra(dir/"controls.csv","case,method,feasible,evaluated,lower,capacity,slot,zero,numeric,records");
    Csv slots(dir/"positions_slot.csv",step82::position_header);
    Csv gates(dir/"positions_controls.csv",step85::position_header);
    Csv rejected(dir/"rejected.csv","case,reason,target,actual");
    rejected.file.close();
    for (const auto& in : inputs) {
        const auto& c = in.c;
        current = c.name;
        const Study study(in);
        auto core = study.audit(in,out);
        const auto& full = core[Full].schedule;
        const auto base = Simulator{}.run(c.dag,c.ps,c.net,full.plan);
        replay(traces,current,full,base);
        // 原审计器按 Step 8.5 的方法编号查同前缀的单窗、多窗和冻结自适应明细。
        std::vector<Result> refs(step85::names.size());
        for (auto m : {Tight, Fast, Multi})
            refs[m == Tight ? 5 : m == Fast ? 6 : 8] = std::move(core[m]);
        for (auto m : {Slot, Pressure, Predict, Shadow}) {
            PlanningWork w;
            auto result = study.run(m,&w).result;
            const auto sim = Simulator{}.run(c.dag,c.ps,c.net,result.schedule.plan);
            const auto plain = study.run(m).result;
            study.verify(result,plain);
            test::identical_replay(base,Simulator{}.run(c.dag,c.ps,c.net,plain.schedule.plan));
            const auto& v = result.counts;
            extra.row(current,names[m],v.feasible,v.evaluated,v.by_lower_bound,v.by_capacity,
                      v.by_slot,v.zero_fallback,v.numeric_fallback,0);
            if (m == Slot) {
                step82::audit_positions(slots.file,c,full,base,result,sim,"slot");
            } else {
                const unsigned k = m == Pressure ? 9 : m == Predict ? 10 : 15;
                check(step85::levels[k] == levels[m], "audit mapping changed");
                refs[k] = std::move(result);
                step85::audit_positions(gates.file,c,full,base,refs,sim,k);
                if (m == Predict) test::identical_trials(refs[8].schedule,refs[k].schedule);
            }
        }
    }
    out.close();
    extra.file.close();
    slots.file.close();
    gates.file.close();
    traces.close();
}

void execute(const fs::path& source, const fs::path& dir, const std::string& mode) {
    fs::create_directories(dir);
    if (mode == "smoke") {
        // 测试与 CI 永远只运行开发图，包括计时循环的两个方向。
        auto dev = step86::cases(source);
        std::vector<Input> examples{dev.front(),dev[29],dev.back()};
        std::string id;
        catalog(dir,examples);
        audit(dir,examples,id);
        std::mt19937 rng(871);
        Csv out(dir/"smoke.csv","case,process,pair,round,order,a,b,a_ns,b_ns,a_trials,b_trials,status");
        Study(examples.front()).timing<All>(out,1,1,rng,contrasts);
        out.file.close();
        std::cout << "verified 3 development inputs, 13 methods\n";
        return;
    }
    auto inputs = step87::cases(source);
    if (mode == "catalog") return catalog(dir,inputs);
    std::ostringstream generated, original;
    generated << std::setprecision(std::numeric_limits<double>::max_digits10);
    for (const auto& x : inputs) serialize(generated,x.c);
    std::ifstream f(dir/"dag.txt",std::ios::binary);
    original << f.rdbuf();
    check(f && original.str() == generated.str(), "catalog mismatch");
    std::string id;
    try {
        if (mode == "audit") return audit(dir,inputs,id);
        if (mode != "1" && mode != "2") throw std::invalid_argument("unknown phase");
        const unsigned process = mode == "1" ? 1 : 2;
        const auto seed = 8706100u + process;
        std::mt19937 rng(seed);
        step82::permute(inputs,rng);
        const auto tick = resolution();
        Csv clock(dir/("clock"+mode+".csv"),"process,seed,resolution_ns,clock_num,clock_den");
        clock.row(mode,seed,tick,Clock::period::num,Clock::period::den);
        clock.file.close();
        Csv out(dir/("timings"+mode+".csv"),
                "case,process,pair,round,order,a,b,a_ns,b_ns,a_trials,b_trials,status");
        for (const auto& x : inputs) {
            id = x.c.name;
            Study(x).timing<All>(out,process,tick,rng,contrasts);
        }
        out.file.close();
    } catch (const std::exception& e) {
        throw std::runtime_error(mode+" "+id+" "+e.what());
    }
}
}  // namespace step87

int main(int argc, char** argv) try {
    if (argc != 4) throw std::invalid_argument("usage: step87_experiment PUBLIC DIR catalog|smoke|audit|1|2");
    step87::execute(argv[1],argv[2],argv[3]);
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
