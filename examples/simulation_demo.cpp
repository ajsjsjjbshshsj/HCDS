#include "hcds/simulator.h"

#include <exception>
#include <iostream>

int main() try {
    hcds::Dag dag;
    const auto a = dag.add_task(20, 8);
    const auto b = dag.add_task(60, 8);
    dag.add_dependency(a, b, 100);

    hcds::NetworkTopology net;
    const auto src = net.add_node("source");
    const auto dst = net.add_node("destination");
    net.add_link(src, dst, 50, 0.5);
    hcds::ProcessorSet processors;
    const auto p = processors.add_processor(10, 16, src);
    const auto q = processors.add_processor(20, 16, dst);

    const auto result = hcds::Simulator{}.run(dag, processors, net, {{p, q}});
    for (const auto& task : result.tasks) {
        std::cout << "Task " << task.task_id << " on P" << task.processor_id
                  << " ready " << task.ready_time_s << " s, compute ["
                  << task.start_time_s << ", " << task.finish_time_s << ") s\n";
    }
    for (const auto& transfer : result.transfers) {
        std::cout << transfer.source_task_id << " -> " << transfer.destination_task_id
                  << " (" << transfer.data_size_bytes << " bytes)\n";
        for (const auto& hop : transfer.hops) {
            std::cout << "Link " << hop.link_id << " [" << hop.start_time_s << ", "
                      << hop.finish_time_s << ") s, wait " << hop.waiting_time_s << " s\n";
        }
    }
    std::cout << "Makespan = " << result.makespan_s << " s\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
