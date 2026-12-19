# Using BENCH400

[Back to the README](../README.md) · [Watch the walkthrough](media/BENCH400-Demo.mp4)

## Start from 5250

Enter `CALL BENCH400/BENCH400` on an OS/400 command line. In the **Benchmark menu**, type the option number into **Selection** and press Enter. Each mode has a setup screen. Press Enter to run or F12 to return to the menu. F6 also starts the run from setup.

### 1. Generic

Generic runs the selected CPU workload or workloads, then IFS, then PF. You can set CPU iterations and the workload independently of IFS and PF file sizes and pass counts. The IFS directory applies to the stream file. PF uses a temporary database file.

![Generic setup with CPU iterations and workload plus separate IFS and PF settings](media/screenshots/generic-setup.png)

The video starts with the 9401-150 defaults, then changes to 1 million iterations of each CPU workload, 1 MiB per disk pass, and two passes for each disk. Those are the settings in the [matching printed report](examples/BENCH400-GENERIC.txt).

### 2. CPU

**Iterations (millions)** accepts 1 through 1,000. The count applies to each workload you select. Use `*ALL` for both workloads, `*INT` for the integer workload, or `*FLOAT` for double-precision floating-point math.

![CPU setup with iterations and the three CPU workload choices](media/screenshots/cpu-setup.png)

### 3. Disk (IFS)

Choose a file size from 1 through 256 MiB and a pass count from 1 through 100. **IFS scratch directory** is an existing absolute path where the job can create a stream file. The 5250 field accepts paths up to 50 characters. `DIR` on `STRBENCH` accepts up to 256.

With a 4 MiB size and 3 passes, BENCH400 writes 12 MiB across the write stage and then reads 12 MiB across the read stage. The temporary file is 4 MiB.

![IFS setup with file size, passes, and the IFS scratch directory](media/screenshots/ifs-setup.png)

### 4. Disk (PF)

Choose the payload size in MiB and the pass count. The ranges match Disk (IFS). BENCH400 uses a native, unkeyed database physical file in the job's `QTEMP` library.

![Physical-file setup with file size and passes](media/screenshots/pf-setup.png)

## Follow, cancel, and print a run

The bar shows progress within the active workload. Its status line describes the operation and shows the pass number for a multi-pass disk test. The results table displays rate, elapsed seconds, and a check value when one applies.

![Active Generic benchmark displaying progress during the second PF write pass](media/screenshots/benchmark-progress.png)

Press **F12** during a run to cancel at the next work boundary. Completed workloads keep their measurements. The active one is marked **Canceled**, and the pending ones are marked **Skipped**. BENCH400 cleans up its scratch files on a handled cancellation.

![Canceled physical-file benchmark with the write stage canceled and the pending read skipped](media/screenshots/benchmark-canceled.png)

On the results screen, press **Enter** or **F12** to return to that benchmark's setup, **F3** to exit, or **F10** to open the print options.

![F10 print options asking whether to include system information](media/screenshots/print-options.png)

Choose `*YES` to include system information or `*NO` to skip collecting it, then press Enter. The default is `*YES`. F12 closes the print options and returns to the results. After printing, `BENCHPRT` is held in the spool. See [viewing and exporting reports](benchmarks-and-reports.md#view-or-export-the-spooled-report).

## Use STRBENCH

Run `BENCH400/STRBENCH` directly from an OS/400 command line or type it and press **F4** to open the prompt. Settings left at `*DFT` come from the [machine defaults table](../README.md#defaults-by-machine-model).

![STRBENCH command prompt showing mode, workload controls, output, pass counts, and system information](media/screenshots/strbench-prompt.png)

| Parameter | Default | Accepted values and behavior |
|---|---|---|
| `MODE` | `*ALL` | `*ALL` for Generic, `*CPU` for CPU, `*DISK` for IFS, or `*PF` for physical-file I/O |
| `CPUMIL` | `*DFT` | 1–1,000 million iterations per selected CPU workload |
| `SIZE` | `*DFT` | 1–256 MiB per IFS pass. In standalone `MODE(*PF)`, an explicit `SIZE` overrides `PFSIZE`. |
| `DIR` | `*DFT` | Absolute IFS scratch directory, up to 256 characters |
| `WORKLOAD` | `*DFT` | `*ALL`, `*INT`, or `*FLOAT` for Generic or CPU mode |
| `PFSIZE` | `*DFT` | 1–256 MiB per physical-file pass |
| `OUTPUT` | `*` | `*` writes completion messages to the job log. `*PRINT` also creates `BENCHPRT`. |
| `IFSPASSES` | `*DFT` | 1–100 IFS passes per stage |
| `PFPASSES` | `*DFT` | 1–100 native physical-file passes per stage |
| `SYSINFO` | `*YES` | `*YES` includes system information when printing. `*NO` skips collecting it. |

These examples use short workloads so you can check each command without a long run.

```cl
BENCH400/STRBENCH MODE(*CPU) CPUMIL(1) WORKLOAD(*INT)
BENCH400/STRBENCH MODE(*CPU) CPUMIL(1) WORKLOAD(*FLOAT)
BENCH400/STRBENCH MODE(*DISK) SIZE(1) IFSPASSES(2) DIR('/tmp')
BENCH400/STRBENCH MODE(*PF) PFSIZE(1) PFPASSES(2)
BENCH400/STRBENCH MODE(*ALL) CPUMIL(1) WORKLOAD(*ALL) SIZE(1) IFSPASSES(2) PFSIZE(1) PFPASSES(2) OUTPUT(*PRINT) SYSINFO(*NO)
```

On an interactive command line, run `DSPJOBLOG` and press F10 for detailed messages, then locate the `STRBENCH` entry. With `OUTPUT(*PRINT)`, use `WRKSPLF` to select the report.

To run in batch, submit the command as a job. This example requests a report with inventory.

```cl
SBMJOB CMD(BENCH400/STRBENCH MODE(*CPU) CPUMIL(1) WORKLOAD(*INT) OUTPUT(*PRINT) SYSINFO(*YES)) JOB(BENCH400) LOG(4 00 *SECLVL)
```

Open `WRKSPLF` after the batch job finishes and select the `BENCHPRT` file belonging to that job.
