import subprocess, csv, re

POINTS = "10000000"
RUNS = 5
THREADS_LIST = [1, 2, 4, 8, 16, 32, 64, 128]
BATCH_K_LIST = [1, 10, 100, 1000, 10000]

def measure(cmd):
    times = []
    for _ in range(RUNS):
        out = subprocess.check_output(cmd, text=True)
        m = re.search(r"TIME=([0-9.]+)", out)
        times.append(float(m.group(1)))
    return sum(times) / len(times)

print("Dang chay Approach 1 (Baseline)...")
t_single = measure(["./app1", POINTS])
print(f"Baseline (Single Thread): {t_single:.6f}s\n")

print("Dang chay Benchmark Approach 2 & Approach 3 (moi muc 5 lan)...")
rows = []
print(f"{'Threads':>7} | {'App2_Time(s)':>12} | {'App2_Speedup':>12} | {'App2_Eff':>8} | {'App3_Time(s)':>12} | {'App3_Speedup':>12}")
print("-" * 78)

for t in THREADS_LIST:
    t2 = measure(["./app2", POINTS, str(t)])
    s2 = t_single / t2
    e2 = s2 / t

    t3 = measure(["./app3", POINTS, str(t)])
    s3 = t_single / t3
    e3 = s3 / t

    rows.append([t, round(t_single, 6), round(t2, 6), round(s2, 4), round(e2, 4), round(t3, 6), round(s3, 4), round(e3, 4)])
    print(f"{t:>7} | {t2:>12.6f} | {s2:>12.4f} | {e2:>8.4f} | {t3:>12.6f} | {s3:>12.4f}")

with open("results_main.csv", "w", newline="") as f:
    w = csv.writer(f)
    w.writerow(["Threads", "T_single", "App2_Time", "App2_Speedup", "App2_Efficiency", "App3_Time", "App3_Speedup", "App3_Efficiency"])
    w.writerows(rows)

print("\nDang chay Trade-off 6.1 (Synchronization Frequency voi 4 luong)...")
tradeoff_rows = []
print(f"{'Batch_k':>7} | {'Avg_Time(s)':>12} | {'Speedup':>10}")
print("-" * 36)
for k in BATCH_K_LIST:
    tk = measure(["./app3_batch", POINTS, "4", str(k)])
    sk = t_single / tk
    tradeoff_rows.append([k, round(tk, 6), round(sk, 4)])
    print(f"{k:>7} | {tk:>12.6f} | {sk:>10.4f}")

with open("results_tradeoff.csv", "w", newline="") as f:
    w = csv.writer(f)
    w.writerow(["Batch_k", "Avg_Time", "Speedup"])
    w.writerows(tradeoff_rows)

print("\nXONG! Da luu results_main.csv va results_tradeoff.csv")
