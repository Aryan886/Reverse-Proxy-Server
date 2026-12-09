"""Collect the numbers used in the IEEE report. Run in Linux/WSL:

    python3 docs/ieee-report/bench/measure.py --proxy out/report-build/reverse_proxy

Ports 8080 and 9001-9003 must be free. Writes results.json next to this file.
"""
import argparse
import http.client
import json
import pathlib
import socket
import statistics
import subprocess
import sys
import threading
import time

ROOT = pathlib.Path(__file__).resolve().parents[3]
BACKEND = ROOT / "examples" / "backend_server.py"
HERE = pathlib.Path(__file__).resolve().parent


def wait_for(port, timeout=5):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=0.2):
                return
        except OSError:
            time.sleep(0.05)
    raise RuntimeError(f"port {port} did not open")


def start(command, port):
    process = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    wait_for(port)
    return process


def get(port, path):
    start_time = time.perf_counter()
    connection = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
    connection.request("GET", path)
    response = connection.getresponse()
    body = response.read().decode().strip()
    connection.close()
    return (time.perf_counter() - start_time) * 1000, response.status, body


def latency(port, path, count):
    for _ in range(20):  # warm-up
        get(port, path)
    return [get(port, path)[0] for _ in range(count)]


def throughput(port, path, clients, seconds=3.0):
    done = [0] * clients
    stop = time.monotonic() + seconds

    def worker(index):
        while time.monotonic() < stop:
            get(port, path)
            done[index] += 1

    threads = [threading.Thread(target=worker, args=(i,)) for i in range(clients)]
    begin = time.monotonic()
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()
    return sum(done) / (time.monotonic() - begin)


def summary(values):
    ordered = sorted(values)
    return {
        "mean": statistics.mean(values),
        "median": statistics.median(values),
        "p95": ordered[int(0.95 * len(ordered)) - 1],
        "p99": ordered[int(0.99 * len(ordered)) - 1],
        "stdev": statistics.stdev(values),
    }


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--proxy", required=True)
    parser.add_argument("--samples", type=int, default=1000)
    options = parser.parse_args()

    backends = {
        9001: start([sys.executable, str(BACKEND), "--port", "9001", "--id", "api-1"], 9001),
        9002: start([sys.executable, str(BACKEND), "--port", "9002", "--id", "api-2"], 9002),
        9003: start([sys.executable, str(BACKEND), "--port", "9003", "--id", "static-1"], 9003),
    }
    proxy = start([options.proxy], 8080)
    results = {}
    try:
        n = options.samples
        results["latency_direct_ms"] = latency(9001, "/api/id", n)
        results["latency_proxy_api_ms"] = latency(8080, "/api/id", n)
        results["latency_proxy_static_ms"] = latency(8080, "/static/item", n)
        results["latency_proxy_404_ms"] = latency(8080, "/unknown", n)

        counts = {}
        sequence = []
        for _ in range(1000):
            body = get(8080, "/api/id")[2]
            counts[body] = counts.get(body, 0) + 1
            if len(sequence) < 12:
                sequence.append(body)
        results["round_robin_counts"] = counts
        results["round_robin_first_12"] = sequence

        statuses = {}
        for path, method in [("/api/id", "GET"), ("/static/item", "GET"),
                             ("/unknown", "GET"), ("/api/id", "POST")]:
            connection = http.client.HTTPConnection("127.0.0.1", 8080, timeout=10)
            connection.request(method, path)
            statuses[f"{method} {path}"] = connection.getresponse().status
            connection.close()
        results["status_codes"] = statuses

        levels = [1, 2, 4, 8, 16]
        results["concurrency_levels"] = levels
        results["throughput_direct_rps"] = [throughput(9001, "/api/id", c) for c in levels]
        results["throughput_proxy_rps"] = [throughput(8080, "/api/id", c) for c in levels]

        # Failover: stop api-2 and keep sending requests.
        backends[9002].terminate()
        backends[9002].wait()
        failover = [get(8080, "/api/id") for _ in range(n)]
        results["failover_latency_ms"] = [f[0] for f in failover]
        results["failover_success"] = sum(1 for f in failover if f[1] == 200)
        results["failover_bodies"] = sorted({f[2] for f in failover})

        backends[9001].terminate()
        backends[9001].wait()
        results["all_down_status"] = get(8080, "/api/id")[1]
    finally:
        for process in [proxy, *backends.values()]:
            if process.poll() is None:
                process.terminate()
                process.wait()

    results["summary"] = {
        key: summary(value) for key, value in results.items()
        if key.endswith("_ms")
    }
    (HERE / "results.json").write_text(json.dumps(results, indent=1))
    print(json.dumps({k: v for k, v in results.items() if not k.endswith("_ms")}, indent=1))


if __name__ == "__main__":
    main()
