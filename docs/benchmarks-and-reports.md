# Measurements and reports

[Back to the README](../README.md) · [Using BENCH400](usage.md)

## How the benchmarks work

BENCH400 runs each selected workload in a single job. On 5250, the progress bar tracks the current workload. The timers cover the measured operation and exclude screen updates.

| Workload | What BENCH400 measures | Result |
|---|---|---|
| CPU integer | One deterministic 32-bit xorshift update per iteration, with a fixed starting value | Elapsed seconds, millions of iterations per second (`Miter/s`), and the final eight-digit hexadecimal checksum |
| CPU floating-point | Four double-precision recurrences. Each iteration performs four multiplies and four additions or subtractions. | Elapsed seconds, millions of floating-point operations per second (`MFLOP/s`), and the sum of the four final states |
| Disk (IFS) sync write | Sequential writes in 64 KiB blocks to an IFS stream file, including `fsync()` on each write pass | Elapsed seconds and MiB/s |
| Disk (IFS) warm read | Sequential reads of the last written stream file, starting at its beginning on every read pass | Elapsed seconds and MiB/s |
| Disk (PF) forced write | Native record writes in 4 KiB records to an unkeyed physical file with `FRCRATIO(16)`. The timing includes closing the file on each write pass. | Elapsed seconds and MiB/s of record payload |
| Disk (PF) warm read | Sequential native record reads, reopening the same physical file for each read pass | Elapsed seconds and MiB/s of record payload |

The CPU iteration count applies separately to each workload. An integer run at the same iteration count should produce the same checksum. The last digits of the floating-point check can vary with compiler rounding and instruction selection.

Each disk mode runs all its write passes, then all its warm read passes. Between write passes, BENCH400 truncates the IFS file or clears the physical-file member. Each read pass covers the last written file. Reads can benefit from caching. The native forced-write ratio controls when database writes are forced during the write pass. [IBM documentation on the force write ratio](https://www.ibm.com/docs/en/i/7.5.0?topic=parameters-frcratio-parameter)

### Calculate and compare rates

- `Miter/s` is the configured CPU iterations in millions divided by the integer workload's elapsed seconds.
- `MFLOP/s` is eight times the configured CPU iterations in millions divided by the floating-point workload's elapsed seconds.
- `MiB/s` is the configured file size in MiB times the pass count, divided by the sum of the measured seconds for that stage.

For example, the Generic walkthrough's IFS writes have two 1 MiB passes. The report shows a total write time of 1.046773 seconds, giving about 1.91 MiB/s. The reported rate is calculated before rounding the displayed elapsed time.

Compare runs with the same mode, CPU workload and iteration count, IFS path, sizes, pass counts, and build settings. Record the machine and OS release, keep competing jobs and cache conditions comparable, and repeat the run to see how much the timings vary.

BENCH400 removes its scratch files after the run, including on handled errors or cancellation. A job that is ended outside BENCH400 can leave a `bench400-*.tmp` stream file in the chosen directory.

## What the printed report contains

F10 in 5250 and `OUTPUT(*PRINT)` in `STRBENCH` generate a held, 132-column spool file named `BENCHPRT`.

1. **Title and build** show the BENCH400 version and the embedded Git commit, if available.
2. **Benchmark configuration** records the actual mode and settings used for the run, including the disk size and passes for each selected disk mode.
3. **Benchmark results** contain overall status and a per-workload table with status, rate, elapsed seconds, and a CPU check value where applicable.
4. **System information** appears when requested. It records the machine name, serial, type and model, processor and main-storage cards, OS release and language, products and PTFs, and DASD units grouped by auxiliary storage pool (ASP).

Per product and release, the inventory shows the total number of PTFs and lists the permanent, temporary, and superseded statuses with entries. A memory-card feature labeled `(catalog)` is a match from the Model 150 catalog. Disk features use the reported type. DASD capacity figures come from the system inventory and are shown in MB. The disk benchmarks report MiB and MiB/s.

`SYSINFO(*NO)` or `*NO` on the F10 prompt skips collecting the inventory, which can take time on a V4R5 system. The example from the video uses that setting.

- [Printed Generic benchmark from the video (.txt)](examples/BENCH400-GENERIC.txt) contains the video's measurements from all six workloads. The screenshots below show a fresh run on the same AS/400 with the same settings.
- [Archived Generic benchmark with system inventory (.txt)](../BENCH400-RSRCH02.txt) shows the report format with hardware, OS, PTF, and DASD sections.

![Displayed BENCHPRT report showing version, configuration, file sizes, and passes](media/screenshots/report-configuration.png)

![Displayed BENCHPRT results with completed CPU, IFS, and PF workloads](media/screenshots/report-results.png)

## View or export the spooled report

From the same interactive job that printed the report, display its most recent `BENCHPRT`.

```cl
DSPSPLF FILE(BENCHPRT) JOB(*) SPLNBR(*LAST)
```

You can also use `WRKSPLF` and option `5` to display an entry. A 132-column report can be wider than the 5250 display. Use the horizontal scroll keys shown in the viewer to inspect long lines.

### Export to a workstation `.txt` file

Find the source spool file's job number, user, job name, and spool file number in `WRKSPLF` or the job's spool list. The commands below use example identifiers. When the report was generated by a remote command or host server job, check for it under the user's `QPRTJOB`. [IBM guide to locating QPRTJOB spool files](https://www.ibm.com/support/pages/finding-and-working-spooled-files-generated-under-qprtjob-job)

Open an FTP session to the AS/400. Run the copy and retrieval in that same session because `QTEMP` belongs to the job that created the file.

```text
quote site namefmt 1
ascii
quote rcmd CRTPF FILE(QTEMP/B4REPORT) RCDLEN(136) SIZE(*NOMAX)
quote rcmd CPYSPLF FILE(BENCHPRT) TOFILE(QTEMP/B4REPORT) JOB(123456/MYUSER/QPADEV0001) SPLNBR(1) CTLCHAR(*PRTCTL)
get /QSYS.LIB/QTEMP.LIB/B4REPORT.FILE/B4REPORT.MBR BENCH400-export.raw
```

`CTLCHAR(*PRTCTL)` adds four print-control characters before each 132-column record. Remove the prefix and right padding to create a readable text file.

```sh
python3 - <<'PY'
from pathlib import Path

records = Path('BENCH400-export.raw').read_bytes().splitlines()
lines = [record[4:].rstrip(b' ') for record in records]
Path('BENCH400-export.txt').write_bytes(b'\n'.join(lines).strip(b'\n') + b'\n')
PY
```

The command produces the same plain-text layout as the [video's example report](examples/BENCH400-GENERIC.txt).
