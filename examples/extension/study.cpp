#include "step86_study.h"
#include "step87_replay.h"
#include "step84_cases.h"

namespace ext {
using namespace step86;
namespace fs = std::filesystem;

enum Variant { Base, Cap, One, Many, Compact, Select, N };
constexpr std::array<L, N> rules{L::Disabled, L::Capacity, L::Tight, L::Fast, L::Compact, L::Select};
constexpr std::array<const char*, N> labels{"full","capacity","tight","fast","compact","select"};
constexpr std::array<std::pair<Variant, Variant>, 8> design{{
    {Base, Cap}, {One, Many}, {Many, Compact}, {One, Compact},
    {Cap, Select}, {Many, Select}, {Compact, Select}, {One, Select}
}};

std::vector<Input> matrix(const fs::path& pub) {
    std::vector<Input> result;
    for (int i = 0; i < 48; ++i) {
        for (int p : {8,16,32}) {
            auto x = inputs::synthetic(100, 4 << (i%4), 880100+i, p, i%16 < 8 ? "last" : "middle",
                                       i%8 < 4 ? "burst" : "spread");
            x.primary = true;
            result.push_back(std::move(x));
        }
    }
    for (int i = 0; i < 12; ++i) {
        for (const auto top : {"direct","middle"}) {
            auto x = inputs::synthetic(50, 4 << (i%4), 880200+i, 8, top, i%8 < 4 ? "burst" : "spread");
            x.family = "small";
            result.push_back(std::move(x));
        }
    }
    for (int i = 0; i < 6; ++i) {
        auto x = inputs::synthetic(1500, i%2 ? 32 : 16, 880300+i, 8, "middle", i%4 < 2 ? "burst" : "spread");
        x.family = "large";
        result.push_back(std::move(x));
    }
    std::ifstream index(pub / "index.txt");
    std::string id;
    while (std::getline(index, id)) {
        if (!id.empty() && id.back() == '\r') id.pop_back();
        check(!id.empty() && id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") ==
              std::string::npos, "invalid workflow ID");
        std::ifstream f(pub / (id+".txt"));
        const auto dag = inputs::parse_public(f);
        for (int p : {8,16}) {
            for (const auto top : {"direct","middle"}) {
                Input x;
                x.group = "public_"+id;
                x.family = "public";
                x.arrival = "na";
                x.speed = "mixed";
                x.layout = "blocked";
                x.topology = top;
                x.c.name = x.group+"_p"+std::to_string(p)+"_"+top;
                x.c.dag = dag;
                inputs::configure(x,p);
                result.push_back(std::move(x));
            }
        }
    }
    check(!index.bad() && result.size() == 206, "incomplete public catalog");
    return result;
}

void catalog(const fs::path& dir, const std::vector<Input>& data) {
    std::ofstream dag;
    dag.exceptions(std::ios::failbit | std::ios::badbit);
    dag.open(dir/"dag.txt",std::ios::binary);
    dag << std::setprecision(17);
    Csv out(dir/"design.csv","case,group,family,topology,seed,arrival,tasks,edges,processors,"
                             "degree,work_mi,bytes,primary,actual");
    for (const auto& x : data) {
        serialize(dag,x.c);
        double work = 0, size = 0;
        std::size_t edges = 0;
        for (const auto& t : x.c.dag.tasks()) {
            work += t.workload_mi;
            for (const auto& e : x.c.dag.adjacency()[t.id]) {
                size += e.data_size_bytes;
                ++edges;
            }
        }
        out.row(x.c.name,x.group,x.family,x.topology,x.seed,x.arrival,x.c.dag.tasks().size(),edges,
                x.c.ps.size(),x.degree,work,size,x.primary,x.actual);
    }
    out.file.close();
    dag.close();
}

Run invoke(const Study& study, Variant m, PlanningWork* detail = nullptr) {
    if (m == Base) return study.run(Full,detail);
    const auto& c = study.c;
    PlanningOptions options{detail != nullptr,true,detail};
    const auto rule = rules[m];
    const auto begin = Clock::now();
    auto r = SpTcaHeftScheduler{}.schedule(c.dag,c.ps,c.net,study.costs,rule,detail != nullptr,options);
    const auto end = Clock::now();
    return {std::move(r),std::chrono::duration_cast<Ns>(end-begin).count()};
}

using Plans = std::array<Result,N>;

void audit_positions(const step45::Case& c, const Plans& refs, Csv& positions) {
    const auto& full = refs[Base].schedule;
    std::vector<step82::audit::Inputs> incoming(c.dag.tasks().size());
    for (const auto& t : c.dag.tasks())
        for (const auto& e : c.dag.adjacency()[t.id]) incoming[e.to].emplace_back(t.id,e.data_size_bytes);
    step82::audit::Prefix prefix(c);
    std::size_t cursor = 0;
    for (TaskId t : full.scheduling_order) {
        const auto& trials = full.trials[t];
        for (std::size_t j = 0; j < trials.size(); ++j, ++cursor) {
            auto row = [&](Variant k) -> const ScreeningRecord& { return refs[k].audit.at(cursor); };
            const auto& one = row(One);
            const auto& fast = row(Many);
            const auto& compact = row(Compact);
            const auto& selected = row(Select);
            const auto p = one.processor;
            for (auto k : {Cap,Many,Compact,Select})
                check(row(k).task == t && row(k).processor == p && row(k).incumbent_s == one.incumbent_s &&
                      row(k).lower_bound_s == one.lower_bound_s, "changed visit or bound");
            auto duration = c.ps.execution_time(c.dag.tasks().at(t),p);
            auto w = step82::audit::inspect(c,incoming[t],p,full,prefix,&row(Cap));
            check(w.has_value(), "missing candidate");
            step82::audit::verify_checks(row(Cap),*w,duration,prefix,"capacity");
            auto verify = [&](Variant k, const char* mode) {
                step84::audit::verify_window(c,incoming[t],full,prefix,row(k),duration,mode);
            };
            verify(One,"tight");
            verify(Many,"fast");
            verify(Compact,"fast");
            check(fast.action == compact.action && fast.subwindow == compact.subwindow, "lost or gained a cut");
            std::size_t remote = 0;
            for (const auto& input : incoming[t])
                remote += full.plan.processor_for_task[input.first] != p && input.second > 0;
            const bool gate = one.checks == 2 && remote >= 8 &&
                              *one.incumbent_s - one.lower_bound_s <= duration;
            check(gate == selected.on2, "unexpected packing gate");
            verify(Select, gate ? "fast" : "tight");
            const auto& expected = gate ? fast : one;
            check(selected.action == expected.action && selected.subwindow == expected.subwindow,
                  "invalid selection");
            const auto trial = std::lower_bound(trials.begin(),trials.end(),p,
                [](const auto& x, auto id){ return x.processor_id < id; });
            check(trial != trials.end() && trial->processor_id == p,"missing trial");
            positions.row(c.name,t,p,j,full.plan.processor_for_task[t],one.incumbent_s,one.lower_bound_s,
                trial->finish_time_s,cut(row(Cap)),cut(one),cut(fast),cut(compact),cut(selected),
                fast.subwindow,selected.on2,selected.subwindow,remote,duration);
        }
        prefix.commit(full,t);
    }
    check(cursor == full.completed_trials && prefix.transfer == full.reservations.size(),"missing position");
}

void audit(const fs::path& dir, const std::vector<Input>& data) {
    std::ofstream traces;
    traces.exceptions(std::ios::badbit | std::ios::failbit);
    traces.open(dir/"replay.txt",std::ios::binary);
    Csv out(dir/"work.csv","case,method,feasible,evaluated,lower,capacity,subwindow,windows,queries,"
                            "trial_hops,shared,peak_bytes,makespan_s");
    Csv positions(dir/"positions.csv","case,task,p,visit,winner,u,l,eft,capacity,tight,fast,compact,"
                                      "select,sub,gate,used,remote,duration");
    Csv totals(dir/"totals.csv","case,makespan_s,wait_s,queued_hops,shared_edges");
    for (const auto& x : data) {
        const Study study(x);
        const auto& c = x.c;
        Plans refs;
        SimulationResult base;
        for (auto k : {Base,Cap,One,Many,Compact,Select}) {
            PlanningWork work;
            auto& ref = refs[k];
            ref = invoke(study,k,&work).result;
            auto sim = Simulator{}.run(c.dag,c.ps,c.net,ref.schedule.plan);
            if (k == Base) {
                base = std::move(sim);
                step87::replay(traces,c.name,ref.schedule,base);
                std::map<std::pair<TaskId, LinkId>,unsigned> uses;
                std::size_t queued = 0, shared = 0;
                for (const auto& tr : base.transfers)
                    for (auto h : tr.hops) {
                        ++uses[{tr.destination_task_id,h.link_id}];
                        queued += h.waiting_time_s > 0;
                    }
                for (const auto& tr : base.transfers)
                    shared += std::any_of(tr.hops.begin(), tr.hops.end(), [&](auto h) {
                        return uses.at({tr.destination_task_id,h.link_id}) > 1;
                    });
                totals.row(c.name,base.makespan_s,base.total_link_wait_time_s,queued,shared);
            } else test::verify_pruning(refs[Base].schedule,base,ref,sim);
            auto light = invoke(study,k).result;
            study.verify(ref,light);
            test::identical_replay(base,Simulator{}.run(c.dag,c.ps,c.net,light.schedule.plan));
            const auto& n = ref.counts;
            out.row(c.name,labels[k],n.feasible,n.evaluated,n.by_lower_bound,n.by_capacity,
                    work.subwindow,work.windows,work.calendar_queries,work.trial_hops,work.shared,
                    work.peak_bytes,base.makespan_s);
        }
        test::identical_trials(refs[Many].schedule,refs[Compact].schedule);
        audit_positions(c,refs,positions);
    }
    traces.close();
    out.file.close();
    positions.file.close();
    totals.file.close();
}

void timing(const fs::path& dir, std::vector<Input>& data, int process) {
    const auto tick = resolution();
    const unsigned seed = 8806100u + process;
    const auto id = std::to_string(process);
    Csv clock(dir/("clock"+id+".csv"),"process,seed,resolution_ns");
    clock.row(id,seed,tick);
    clock.file.close();
    std::mt19937 rng(seed);
    step82::permute(data,rng);
    Csv out(dir/("time"+id+".csv"),"case,process,a,b,round,order,a_ns,b_ns");
    for (const auto& x : data) {
        Study study(x);
        Plans refs;
        for (auto k : {Base,Cap,One,Many,Compact,Select}) {
            refs[k] = invoke(study,k).result;
            test::identical_commits(refs[Base].schedule,refs[k].schedule);
        }
        auto contrasts = design;
        step82::permute(contrasts,rng);
        for (const auto& [a,b] : contrasts) {
            auto order = step82::balanced_orders(rng);
            for (std::size_t i = 0; i <= order.size(); ++i) {
                const bool ab = i ? order[i-1] : !order[0];
                auto first = invoke(study, ab ? a : b);
                auto second = invoke(study, ab ? b : a);
                auto& left = ab ? first : second;
                auto& right = ab ? second : first;
                study.verify(refs[a],left.result);
                study.verify(refs[b],right.result);
                if (!i) continue;
                out.row(x.c.name,process,labels[a],labels[b],i-1,ab ? "AB" : "BA",left.ns,right.ns);
                check(std::min(left.ns,right.ns) >= tick,"below clock resolution");
            }
        }
        out.file.flush();
    }
    out.file.close();
}

void smoke(const fs::path& dir) {
    fs::create_directories(dir);
    std::vector<Input> examples;
    examples.push_back(inputs::synthetic(100,16,86001,8,"middle","burst"));
    examples.push_back(inputs::synthetic(50,4,86001,8,"direct","spread"));
    examples.push_back(inputs::synthetic(100,8,86001,8,"last","burst"));
    PlanningWork selected;
    invoke(Study(examples.back()), Select, &selected);
    check(selected.subwindow == 2,"selector failed on a development input with two additional cuts");
    for (bool tie : {false,true}) {
        Input x;
        x.c = step84::local_overload(tie);
        const Study study(x);
        PlanningWork work;
        const auto result = invoke(study, Compact, &work).result;
        check(result.schedule.plan.processor_for_task[3] == (tie ? 3u : 4u) &&
              work.subwindow == (tie ? 0u : 1u), "wrong winner in tie/overload");
        examples.push_back(std::move(x));
    }
    catalog(dir,examples);
    audit(dir,examples);
    timing(dir,examples,1);
    timing(dir,examples,2);
}
} // namespace ext

int main(int argc, char** argv) try {
    if (argc < 3) throw std::invalid_argument("usage: window_study PHASE OUTPUT [PUBLIC]");
    const std::string mode = argv[1];
    const std::filesystem::path dir(argv[2]);
    if (mode == "smoke") {
        ext::smoke(dir);
        return 0;
    }
    if (argc != 4) throw std::invalid_argument("public directory required");
    auto inputs = ext::matrix(argv[3]);
    if (mode == "catalog") {
        ext::catalog(dir,inputs);
        return 0;
    }
    std::ostringstream generated, original;
    generated << std::setprecision(17);
    for (const auto& x : inputs) step86::serialize(generated,x.c);
    std::ifstream f(dir/"dag.txt",std::ios::binary);
    original << f.rdbuf();
    test::check(f && original.str() == generated.str(),"input changed since catalog");
    if (mode == "audit") ext::audit(dir,inputs);
    else if (mode == "1" || mode == "2") ext::timing(dir,inputs,std::stoi(mode));
    else throw std::invalid_argument("unknown phase");
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
