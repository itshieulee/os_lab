import csv
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt

threads, t_single, t2, s2, e2, t3, s3, e3 = [], [], [], [], [], [], [], []
with open("results_main.csv") as f:
    for row in csv.DictReader(f):
        threads.append(int(row["Threads"]))
        t_single.append(float(row["T_single"]))
        t2.append(float(row["App2_Time"]))
        s2.append(float(row["App2_Speedup"]))
        e2.append(float(row["App2_Efficiency"]))
        t3.append(float(row["App3_Time"]))
        s3.append(float(row["App3_Speedup"]))
        e3.append(float(row["App3_Efficiency"]))

batch_k, tk, sk = [], [], []
with open("results_tradeoff.csv") as f:
    for row in csv.DictReader(f):
        batch_k.append(int(row["Batch_k"]))
        tk.append(float(row["Avg_Time"]))
        sk.append(float(row["Speedup"]))

x_pos = range(len(threads))
x_labels = [str(t) for t in threads]

# 1. Execution Time vs Threads
plt.figure(figsize=(8, 5))
plt.plot(x_pos, t2, marker='o', linewidth=2, label='Approach 2 (Local Accumulation)')
plt.plot(x_pos, t3, marker='s', linewidth=2, label='Approach 3 (Shared Mutex)')
plt.axhline(y=t_single[0], color='gray', linestyle='--', label=f'Baseline Single Thread ({t_single[0]:.4f}s)')
plt.xticks(x_pos, x_labels)
plt.xlabel('Number of Threads')
plt.ylabel('Average Execution Time (seconds)')
plt.title('Execution Time vs. Number of Threads (10^7 points, 2 CPU Cores)')
plt.grid(True, linestyle=':', alpha=0.7)
plt.legend()
plt.tight_layout()
plt.savefig('1_execution_time.png', dpi=200)
plt.close()

# 2. Speedup vs Threads
plt.figure(figsize=(8, 5))
plt.plot(x_pos, s2, marker='o', linewidth=2, label='Approach 2 (Local Accumulation)')
plt.plot(x_pos, s3, marker='s', linewidth=2, label='Approach 3 (Shared Mutex)')
plt.axhline(y=2.0, color='green', linestyle='--', label='Theoretical Max Speedup (2 Cores)')
plt.axhline(y=1.0, color='gray', linestyle=':', label='Baseline (Speedup = 1.0)')
plt.xticks(x_pos, x_labels)
plt.xlabel('Number of Threads')
plt.ylabel('Speedup (T_single / T_parallel)')
plt.title('Speedup vs. Number of Threads (2 CPU Cores)')
plt.grid(True, linestyle=':', alpha=0.7)
plt.legend()
plt.tight_layout()
plt.savefig('2_speedup.png', dpi=200)
plt.close()

# 3. Parallel Efficiency vs Threads
plt.figure(figsize=(8, 5))
plt.plot(x_pos, e2, marker='o', linewidth=2, label='Approach 2 (Local Accumulation)')
plt.plot(x_pos, e3, marker='s', linewidth=2, label='Approach 3 (Shared Mutex)')
plt.xticks(x_pos, x_labels)
plt.xlabel('Number of Threads')
plt.ylabel('Parallel Efficiency (Speedup / Threads)')
plt.title('Parallel Efficiency vs. Number of Threads')
plt.grid(True, linestyle=':', alpha=0.7)
plt.legend()
plt.tight_layout()
plt.savefig('3_efficiency.png', dpi=200)
plt.close()

# 4. Trade-off 6.1: Synchronization Frequency
fig, ax1 = plt.subplots(figsize=(8, 5))
k_pos = range(len(batch_k))
k_labels = [str(k) for k in batch_k]

color1 = 'tab:blue'
ax1.set_xlabel('Batch Size k (Update Shared Counter Every k Iterations)')
ax1.set_ylabel('Execution Time (seconds)', color=color1)
ax1.plot(k_pos, tk, marker='o', linewidth=2, color=color1, label='Execution Time')
ax1.tick_params(axis='y', labelcolor=color1)
ax1.set_xticks(k_pos)
ax1.set_xticklabels(k_labels)
ax1.grid(True, linestyle=':', alpha=0.7)

ax2 = ax1.twinx()
color2 = 'tab:red'
ax2.set_ylabel('Speedup', color=color2)
ax2.plot(k_pos, sk, marker='s', linewidth=2, linestyle='--', color=color2, label='Speedup')
ax2.tick_params(axis='y', labelcolor=color2)

plt.title('Trade-Off 6.1: Synchronization Frequency (4 Threads, 10^7 points)')
fig.tight_layout()
plt.savefig('4_tradeoff_batch_k.png', dpi=200)
plt.close()

print("Da ve xong 4 bieu do PNG!")
