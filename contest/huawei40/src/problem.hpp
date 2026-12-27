#pragma once

#include <iosfwd>
#include <vector>

namespace hw40 {

struct Tensor {
    int to;
    int size;
};

struct Kernel {
    int duration = 0;
    int indegree = 0;
    int input_size = 0;
    std::vector<Tensor> outputs;
};

struct Request {
    int arrival = 0;
    int tensor_sum = 0;
    std::vector<Kernel> kernels;
};

// Slot zero is unused for all three protocol IDs. Only received requests exist.
struct Problem {
    int count = 0;
    int concurrency = 0;
    std::vector<int> capacity;
    std::vector<Request> requests{1};
    int kernel_count = 0;
    int total_duration = 0;

    bool all_arrived() const { return int(requests.size()) == count + 1; }
    int deadline() const { return requests.back().arrival + total_duration; }
};

struct Launch {
    int id;
    int node;
    int start;
    int gpu;
};

Problem read_header(std::istream& in);
void read_round(std::istream& in, Problem& p, int t);
Problem read_case(std::istream& in);
void write_header(std::ostream& out, const Problem& p);
void write_round(std::ostream& out, const Problem& p, int t, int& next_id);
void write_decisions(std::ostream& out, const std::vector<Launch>& launches);

}  // namespace hw40
