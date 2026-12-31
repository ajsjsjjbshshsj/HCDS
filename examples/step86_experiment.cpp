#include "step86_study.h"

namespace step86 {
void execute(const std::filesystem::path& source, const std::filesystem::path& dir,
             const std::string& mode) {
    std::filesystem::create_directories(dir);
    auto inputs = cases(source);
    check(inputs.size() == 99, "unexpected Step 8.6 input count");
    if (mode == "smoke") inputs = {inputs.front(),inputs[29],inputs.back()};
    std::string id;
    try {
        if (mode == "smoke" || mode == "audit") {
            Csv errors(dir/"rejected.csv","case,reason,target,actual");
            for (const auto& x : rejected()) errors.row(x.name,x.reason,x.target,x.actual);
            errors.file.close();
            std::ofstream manifest;
            manifest.exceptions(std::ios::failbit | std::ios::badbit);
            manifest.open(dir/"dag.txt",std::ios::binary);
            manifest << std::setprecision(std::numeric_limits<double>::max_digits10);
            Evidence out(dir);
            for (const auto& x : inputs) {
                id = x.c.name;
                serialize(manifest,x.c);
                Study(x).audit(x,out);
            }
            out.close();
            manifest.close();
            std::cout << "verified " << inputs.size() << " inputs, 9 methods each\n";
            return;
        }
        if (mode != "1" && mode != "2") throw std::invalid_argument("expected audit|smoke|1|2");
        // 两个计时进程各自重建全部输入并逐字核对。禁止只按实例名配对。
        std::ostringstream rebuilt;
        rebuilt << std::setprecision(std::numeric_limits<double>::max_digits10);
        for (const auto& x : inputs) serialize(rebuilt,x.c);
        std::ifstream original(dir/"dag.txt", std::ios::binary);
        std::ostringstream expected;
        expected << original.rdbuf();
        check(original && rebuilt.str() == expected.str(), "timed input differs from audit");
        const unsigned process = mode == "1" ? 1 : 2;
        const unsigned seed = 8606100 + process;
        std::mt19937 rng(seed);
        step82::permute(inputs, rng);
        const auto tick = resolution();
        Csv info(dir/("clock"+mode+".csv"),"process,seed,resolution_ns,clock_num,clock_den");
        info.row(mode,seed,tick,Clock::period::num,Clock::period::den);
        info.file.close();
        Csv out(dir/("timings"+mode+".csv"),
            "case,process,pair,round,order,a,b,a_ns,b_ns,a_trials,b_trials,status");
        for (const auto& x : inputs) {
            id = x.c.name;
            Study(x).timing<Count>(out, process, tick, rng, pairs);
        }
        out.file.close();
        std::cout << "timed " << inputs.size() << " inputs, process " << mode << '\n';
    } catch (const std::exception& e) {
        throw std::runtime_error(mode+" "+id+" "+e.what());
    }
}
}  // namespace step86

int main(int argc, char** argv) try {
    if (argc != 4) throw std::invalid_argument("usage: step86_experiment PUBLIC DIR smoke|audit|1|2");
    step86::execute(argv[1],argv[2],argv[3]);
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
