#include "simulation_runtime.h"
#include "test_support.h"

#include <string>
#include <utility>

using namespace hcds;
using namespace hcds::detail;
using namespace test;

int main() try {
    Dag dag;
    dag.add_task(2, 1);
    dag.add_task(0, 1);
    dag.add_task(1, 1);
    dag.add_dependency(0, 2, 4);
    dag.add_dependency(1, 2, 1);
    ProcessorSet processors;
    processors.add_processor(2, 1, 0);
    TaskStateMachine tasks(dag, processors, {{0, 0, 0}});
    rejects<std::logic_error>([&] { tasks.start(0, 0); }, "skipped ready");
    rejects<std::logic_error>([&] { tasks.ready(2, 0); }, "missing predecessors");
    tasks.ready(0, 0);
    tasks.ready(1, 0);
    rejects<std::logic_error>([&] { tasks.ready(0, 0); }, "duplicate ready");
    rejects<std::logic_error>([&] { tasks.complete(0, 1); }, "skipped running");

    ProcessorRuntime slot;
    EventQueue events;
    slot.enqueue(tasks.get(1));
    slot.enqueue(tasks.get(0));
    slot.dispatch(0, tasks, events);
    slot.dispatch(0, tasks, events);
    check(tasks.get(0).state == TaskState::Running && tasks.get(1).state == TaskState::Ready,
          "processor exclusivity and ID order");
    check(events.pop().event_time_s == 1 && events.empty(), "one completion");
    rejects<std::logic_error>([&] { tasks.complete(0, 0); }, "premature completion");
    rejects<std::logic_error>([&] { slot.release(1); }, "wrong owner");
    tasks.complete(0, 1);
    slot.release(0);
    rejects<std::logic_error>([&] { tasks.start(0, 1); }, "restarted completed task");
    tasks.predecessor_completed(2);
    tasks.input_arrived(2);
    check(!tasks.can_ready(2), "second predecessor pending");
    slot.dispatch(1, tasks, events);
    check(events.pop().event_time_s == 1 && tasks.get(1).start_time_s == 1, "zero work");
    tasks.complete(1, 1);
    slot.release(1);
    tasks.predecessor_completed(2);
    rejects<std::logic_error>([&] { tasks.ready(2, 1); }, "missing final input");
    tasks.input_arrived(2);
    tasks.ready(2, 2);
    check(tasks.get(2).ready_time_s == 2, "both inputs arrived");

    // 正常无环输入不会死锁。模拟末尾丢失完成通知，直接验证引擎的收尾检查。
    tasks.start(2, 2);
    try {
        std::move(tasks).take_completed();
        check(false, "returned partial result");
    } catch (const std::runtime_error& error) {
        const std::string message = error.what();
        check(message.find("deadlock") != std::string::npos &&
              message.find("task 2 Running") != std::string::npos, "deadlock diagnostic");
    }
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
