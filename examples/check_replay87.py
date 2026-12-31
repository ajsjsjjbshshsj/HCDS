"""Check the Full archive against the matching DAG without invoking the scheduler."""
from collections import Counter, defaultdict, deque
import gzip
from itertools import zip_longest
import math
from pathlib import Path
import zlib


def require(ok, message):
    if not ok:
        raise ValueError(message)


def number(s):
    x = float(s)
    require(math.isfinite(x) and x >= 0, "invalid time or work")
    return x


def blocks(path):
    opener = gzip.open if path.suffix == ".gz" else open
    with opener(path, "rt", encoding="ascii") as stream:
        name, rows = None, deque()
        for line in stream:
            fields = line.split()
            require(fields, "blank row")
            if fields[0] == "case":
                if name is not None:
                    yield name, rows
                _, name = fields
                rows = deque()
            else:
                require(name is not None, "unframed row")
                rows.append(fields)
        if name is not None:
            yield name, rows


def take(rows, tag):
    require(rows and rows[0][0] == tag, f"expected {tag}")
    return rows.popleft()[1:]


def _graph(rows, info):
    rank, = take(rows, "rank")
    require(number(rank) > 0, "rank bandwidth")
    work, edge_order, edges, machines, links = [], Counter(), {}, [], []
    for i in range(int(info["tasks"])):
        key, mi, memory = take(rows, "task")
        require(int(key) == i, "task id")
        work.append((number(mi), number(memory)))
    for _ in range(int(info["edges"])):
        src, dst, size = take(rows, "edge")
        u, v = int(src), int(dst)
        require(0 <= u < len(work) and 0 <= v < len(work), "unknown endpoint")
        edges[u, v, edge_order[u]] = number(size)
        edge_order[u] += 1
    for p in range(int(info["processors"])):
        key, node, speed, memory = take(rows, "processor")
        require(int(key) == p and number(speed) > 0, "processor")
        machines.append((int(node), number(speed), number(memory)))
    n, = take(rows, "nodes")
    require(all(0 <= node < int(n) for node, _, _ in machines), "unknown machine endpoint")
    while rows:
        key, u, v, bw, latency = take(rows, "link")
        require(int(key) == len(links) and number(bw) > 0 and
                0 <= int(u) < int(n) and 0 <= int(v) < int(n), "link")
        links.append((int(u), int(v), number(bw), number(latency)))
    return work, edges, machines, links


def _transfers(rows, order, tasks, machines, links, edges, paths, actual):
    """Check each dependency in the phase's own order, then each link in service order."""
    calendars, requests, arrivals = defaultdict(list), [], defaultdict(float)
    for key, size in edges.items():
        u, v, _ = key
        if not size or tasks[u][0] == tasks[v][0]:
            arrivals[v] = max(arrivals[v], tasks[u][-1])
    for index, key in enumerate(order):
        i, src, dst, dep, size, h, *nodes = take(rows, "transfer" if actual else "reserve")
        u, v, _ = key
        route = list(map(int, nodes))
        require(int(i) == index and (int(src), int(dst), int(dep)) == key and
                number(size) == edges[key] and len(route) == int(h) + 1 and route and
                route[0] == machines[tasks[u][0]][0] and route[-1] == machines[tasks[v][0]][0],
                "transfer identity or endpoints")
        ready = tasks[u][-1]
        ids = []
        for j in range(int(h)):
            k, raw, begin, end, wait, batch = take(rows, "hop")
            link = int(raw)
            require(int(k) == j and 0 <= link < len(links), "hop id")
            a, b, bandwidth, latency = links[link]
            service = latency + edges[key] / bandwidth
            start, finish, delay = map(number, (begin, end, wait))
            require(route[j:j+2] == [a, b] and start >= ready and delay == start - ready
                    and finish == start + service and finish > start, "hop timing or path")
            # Frozen tasks and actual network services are strictly positive. Completion events
            # therefore enter the first batch at their timestamp, even with zero-byte dependencies.
            require(batch == ("0" if actual else "-"), "invalid request round")
            calendars[link].append((start, finish))
            requests.append(((ready, u, v, int(dep), j, link), start, finish, service, delay))
            ids.append(link)
            ready = finish
        require(paths.setdefault(key, ids) == ids, "changed replay route")
        arrivals[v] = max(arrivals[v], ready)
    require(all(arrivals[i] == task[1] for i, task in tasks.items()), "input readiness")
    for intervals in calendars.values():
        last = 0.0
        for start, finish in sorted(intervals):
            require(start >= last, "overlapping link uses")
            last = finish
    if actual:
        # C++ accumulates service itself, not finish - start, and in request order.
        # Explicit += preserves the same rounding on Python versions with compensated sum().
        service_sum = wait_sum = 0.0
        queued = 0
        free = defaultdict(float)
        for request, start, finish, service, delay in sorted(requests):
            link = request[-1]
            require(start == max(request[0], free[link]), "request order")
            free[link] = finish
            service_sum += service
            wait_sum += delay
            queued += delay > 0
        return service_sum, wait_sum, queued


def _check(rows, graph, info):
    work, edges, machines, links = _graph(graph, info)
    n, p, count, reserves, transfers = map(int, take(rows, "size"))
    require((n, p) == (len(work), len(machines)) and n > 0 and p > 0, "wrong size")
    plans, trials = {}, 0
    for _ in range(n):
        task, cpu, rank, *times = take(rows, "plan")
        i = int(task)
        require(0 <= i < n and i not in plans and number(rank) >= 0, "bad plan")
        expected = (int(cpu), *map(number, times))
        feasible = []
        for q, (_, speed, memory) in enumerate(machines):
            if work[i][1] > memory:
                continue
            a, b, r, s, e = take(rows, "trial")
            ready, start, finish = map(number, (r, s, e))
            require((int(a), int(b)) == (i, q) and start >= ready and finish > start
                    and finish == start + work[i][0] / speed, "trial identity or timing")
            feasible.append((q, ready, start, finish))
        require(feasible and expected == min(feasible, key=lambda x: (x[3], x[0])), "Full winner")
        plans[i] = expected
        trials += len(feasible)
    require(trials == count, "trial count")
    slots, seen = [], set()
    for q in range(p):
        x, size, *ids = map(int, take(rows, "slot"))
        require(q == x and size == len(ids), "slot count")
        end = 0.0
        for i in ids:
            require(i in plans and i not in seen and plans[i][0] == q and plans[i][2] >= end,
                    "slot membership or overlap")
            seen.add(i)
            end = plans[i][3]
        slots.append(ids)
    predicted, = take(rows, "predicted")
    require(len(seen) == n and number(predicted) == max(v[3] for v in plans.values()), "prediction")
    prefix = {i: j for j, i in enumerate(plans)}
    require(all(prefix[u] < prefix[v] for u, v, _ in edges), "non-topological plan")
    remote = [k for k, size in edges.items() if size and plans[k[0]][0] != plans[k[1]][0]]
    require(reserves == transfers == len(remote), "transfer count")
    paths = {}
    _transfers(rows, sorted(remote, key=lambda k: (prefix[k[1]], k[0], k[2])), plans,
               machines, links, edges, paths, False)
    tasks, computation = {}, 0.0
    for i in range(n):
        key, cpu, duration, state, r, s, e = take(rows, "task")
        q = plans[i][0]
        ready, start, finish = map(number, (r, s, e))
        require(int(key) == i and int(cpu) == q and state == "completed"
                and number(duration) == work[i][0] / machines[q][1]
                and finish == start + number(duration) and finish > start, "replay task")
        tasks[i] = (q, ready, start, finish)
        computation += finish - start
    for ids in slots:
        end = 0.0
        for i in ids:
            _, ready, start, finish = tasks[i]
            require(start == max(ready, end), "fixed slot replay order")
            end = finish
    service, wait, queued = _transfers(rows, remote, tasks, machines, links, edges, paths, True)
    usage = Counter((v, link) for (_, v, _), path in paths.items() for link in path)
    shared = sum(any(usage[v, link] > 1 for link in path) for (_, v, _), path in paths.items())
    require(tuple(map(number, take(rows, "totals"))) == (computation, service, wait), "totals")
    end, = take(rows, "end")
    require(not rows and number(end) == max(t[3] for t in tasks.values()) == number(info["makespan_s"])
            and wait == number(info["wait_s"]) and queued == int(info["queued_hops"])
            and shared == int(info["shared_edges"]), "end or input summary")


def verify_replay(path, inputs):
    """Require exactly one complete block per case and the matching sibling dag.txt[.gz]."""
    path = Path(path)
    graph = path.with_name("dag.txt.gz" if path.suffix == ".gz" else "dag.txt")
    seen = set()
    name = "catalog"
    try:
        for replay, dag in zip_longest(blocks(path), blocks(graph)):
            require(replay and dag, "missing replay or graph")
            name, rows = replay
            require(name == dag[0] and name in inputs and name not in seen, "unknown or duplicate case")
            seen.add(name)
            _check(rows, dag[1], inputs[name])
        require(seen and seen == inputs.keys(), "incomplete case set")
    except (ValueError, KeyError, ArithmeticError, OSError, EOFError, zlib.error) as exc:
        raise ValueError(f"invalid replay {name}: {exc}") from exc
