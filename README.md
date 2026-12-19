# BENCH400

BENCH400 measures CPU speed and sequential storage throughput on an AS/400 running OS/400 V4R5. Run it from a 5250 menu, from the `STRBENCH` command, or as a batch job. The 5250 interface, command, and printed report were verified on a 9401-150 running V4R5M0.

[Watch the 5250 walkthrough](docs/media/BENCH400-Demo.mp4) · [Read the walkthrough’s printed report](docs/examples/BENCH400-GENERIC.txt) · [See a report with system inventory](BENCH400-RSRCH02.txt)

![BENCH400 main menu showing Generic, CPU, Disk IFS, and Disk PF](docs/media/screenshots/benchmark-menu.png)

## Quick start

1. From a workstation with Python 3, run `python3 deploy.py <host> <user>` and enter the FTP password when prompted. The target needs the ILE C compiler, `QSYSINC`, and an IBM FTP server that accepts `RCMD`. See [installation and upgrades](docs/installation.md) for the required objects and a manual build.
2. On the AS/400, enter `CALL BENCH400/BENCH400`. If `BENCH400` is on the library list, `CALL BENCH400` works as well.
3. Select a mode and press Enter. Review the settings, then press Enter again to start. F12 cancels at the next work boundary during a run.
4. On the results screen, press F10, choose whether to include system information, and press Enter. The report is held in the spool as `BENCHPRT`.

| 5250 selection | `MODE` | What it runs |
|---|---|---|
| 1. Generic | `*ALL` | Selected CPU workloads, IFS write and read, and physical-file write and read |
| 2. CPU | `*CPU` | Integer, floating-point, or both workloads in one job |
| 3. Disk (IFS) | `*DISK` | Synchronized sequential writes and warm reads through an IFS stream file |
| 4. Disk (PF) | `*PF` | Forced sequential writes and warm reads through a native database physical file |

## Defaults by machine model

BENCH400 looks up the detected machine type and model at startup. The table supplies the starting values in 5250 and for each `STRBENCH` setting left at `*DFT`. You can override any setting.

| Machine type and model | CPU iterations per workload (millions) | CPU workload | IFS size (MiB) | IFS passes | IFS directory | PF size (MiB) | PF passes |
|---|---:|---|---:|---:|---|---:|---:|
| 9401-150 | 10 | `*INT` | 8 | 16 | `/tmp` | 1 | 10 |
| Unlisted or undetected | 10 | `*ALL` | 8 | 1 | `/tmp` | 1 | 1 |

![Generic benchmark setup on the 9401-150, showing the default CPU and disk settings](docs/media/screenshots/generic-setup.png)

## Command-line examples

```cl
BENCH400/STRBENCH
BENCH400/STRBENCH MODE(*CPU) CPUMIL(10) WORKLOAD(*FLOAT)
BENCH400/STRBENCH MODE(*DISK) SIZE(4) IFSPASSES(3) DIR('/tmp')
BENCH400/STRBENCH MODE(*PF) PFSIZE(1) PFPASSES(2)
BENCH400/STRBENCH CPUMIL(1) WORKLOAD(*ALL) SIZE(1) IFSPASSES(2) PFSIZE(1) PFPASSES(2) OUTPUT(*PRINT) SYSINFO(*NO)
```

The last command uses the same workload settings as the video’s Generic run. Press F4 to prompt for all parameters. By default, `STRBENCH` writes measurements to the job log. Use `OUTPUT(*PRINT)` to create the same kind of report as F10. `SYSINFO(*NO)` skips the report’s inventory collection.

## Reading the results

CPU rate is shown in millions of iterations per second (`Miter/s`) or millions of floating-point operations per second (`MFLOP/s`). Disk rate is shown in `MiB/s`, based on all bytes and measured time for the configured passes. Warm reads can use cached data. The CPU check values help confirm that runs at the same settings executed the expected workload.

The progress bar tracks the current workload. During repeated I/O, the status line shows the pass number. The table keeps completed rows visible as the remaining tests run.

![Generic results on the 5250 status screen with CPU, IFS, and physical-file measurements](docs/media/screenshots/generic-results.png)

Open the held report from the same job with `DSPSPLF FILE(BENCHPRT) JOB(*) SPLNBR(*LAST)` or use `WRKSPLF` to find reports from other jobs. The report starts with the BENCH400 version, configuration, and results. Its optional system section adds the hardware, OS, PTF, and disk inventory.

## Documentation

- [Installation and upgrades](docs/installation.md) covers FTP deployment, manual native builds, the source layout, model defaults, and a POSIX smoke test.
- [Using BENCH400](docs/usage.md) walks through the four 5250 modes, progress and cancellation, and every `STRBENCH` parameter.
- [Measurements and reports](docs/benchmarks-and-reports.md) explains what is timed, how checks and rates are calculated, and how to view and export a spooled report.
- [IBM CPW and RAMP-C enhancement proposal](enhancements/ibm-cpw-and-ramp-c-ratings.md) describes the planned work on IBM ratings.
