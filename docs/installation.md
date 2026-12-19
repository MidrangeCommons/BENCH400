# Installation and upgrades

[Back to the README](../README.md)

## Requirements

| Where | Requirement |
|---|---|
| AS/400 | OS/400 V4R5, the ILE C compiler, and the System Openness Includes library `QSYSINC` |
| AS/400 | A profile authorized to create or update the `BENCH400` library and its objects |
| Workstation | Python 3 for the deploy script. Git is optional and supplies the build commit when available. |
| Network | The IBM FTP server must be reachable and allow `RCMD` for automated deployment. FTP sends the credentials in clear text, so use a trusted network. |

A 5250 session is needed for `CALL BENCH400/BENCH400`. `STRBENCH` can run in either an interactive or a batch job. The IFS benchmark also needs a writable scratch directory with room for one file of the configured size.

## Automated deployment

From the repository directory on your workstation, run the following command and enter the FTP password when prompted.

```sh
python3 deploy.py <host> <user>
```

For unattended deployment, supply the password to the process in `BENCH400_FTP_PASSWORD`. The script creates the library and source files as needed, transfers the source members in ASCII mode, and builds or updates the printer file, display file, program, and command.

Deployments from a Git working tree embed an abbreviated commit ID. A `-dirty` suffix means the working tree had changes when the source was uploaded. Builds without Git metadata show `commit unavailable` in the report.

Once the build succeeds, verify the interactive menu and run a small command-line benchmark.

```cl
CALL BENCH400/BENCH400
BENCH400/STRBENCH MODE(*CPU) CPUMIL(1) WORKLOAD(*INT)
```

## Manual native build

Create the application library and the three source physical files on the AS/400. `RCDLEN(112)` provides room for the source text and its sequence and date fields.

```cl
CRTLIB LIB(BENCH400) TEXT('BENCH400 benchmarks')
CRTSRCPF FILE(BENCH400/QCSRC) RCDLEN(112)
CRTSRCPF FILE(BENCH400/QDDSSRC) RCDLEN(112)
CRTSRCPF FILE(BENCH400/QCMDSRC) RCDLEN(112)
```

Transfer the source members in ASCII mode. If you use FTP, set `SITE NAMEFMT 1` before uploading to the `/QSYS.LIB` paths.

| Repository file | Source member | Role |
|---|---|---|
| [`src/bench400.c`](../src/bench400.c) | `BENCH400/QCSRC(BENCH400)` | Benchmarks, terminal handling, defaults, and spool reports |
| [`src/benchdsp.dspf`](../src/benchdsp.dspf) | `BENCH400/QDDSSRC(BENCHDSP)` | 5250 display file DDS |
| [`src/strbench.cmd`](../src/strbench.cmd) | `BENCH400/QCMDSRC(STRBENCH)` | Command definition, prompts, and parameter ranges |

For example, the C member resolves to `/QSYS.LIB/BENCH400.LIB/QCSRC.FILE/BENCH400.MBR`.

Compile the native objects.

```cl
CRTPRTF FILE(BENCH400/BENCHPRT) SRCFILE(*NONE) DEVTYPE(*SCS) PAGESIZE(66 132) SPOOL(*YES) HOLD(*YES)
CRTDSPF FILE(BENCH400/BENCHDSP) SRCFILE(BENCH400/QDDSSRC) SRCMBR(BENCHDSP) DFRWRT(*NO) RSTDSP(*YES) DTAQ(QTEMP/B4CANCEL)
CRTBNDC PGM(BENCH400/BENCH400) SRCFILE(BENCH400/QCSRC) SRCMBR(BENCH400) SYSIFCOPT(*IFSIO) OPTIMIZE(30)
CRTCMD CMD(BENCH400/STRBENCH) PGM(BENCH400/BENCH400) SRCFILE(BENCH400/QCMDSRC) SRCMBR(STRBENCH)
```

`QTEMP/B4CANCEL` is created when the 5250 program opens. The printer file uses 132 columns for the report banners and inventory rows. The C program's optimization setting affects the CPU workloads, so record it if you compare a custom build with a standard deployment.

## Upgrade an existing installation

1. Exit open BENCH400 screens and let any running benchmarks finish.
2. Run `deploy.py` again to upload and replace the native objects. For a manual build, add `REPLACE(*YES)` to `CRTDSPF`, `CRTBNDC`, and `CRTCMD`.
3. If `BENCHPRT` already exists, use `CHGPRTF FILE(BENCH400/BENCHPRT) PAGESIZE(*SAME 132)` to set the report width.
4. Reopen the menu and press F4 on `BENCH400/STRBENCH` to check the interface and command parameters.

## Model defaults and source maintenance

The native [`model_defaults` table](../src/bench400.c) is keyed by the four-character machine type and three-character model. Each entry supplies CPU iterations, CPU workload, IFS size and passes, scratch directory, and PF size and passes. Add a row there and update the [published defaults table](../README.md#defaults-by-machine-model) when a model's settings are established. Rebuild the program to pick up the new entry.

`STRBENCH` maps `*DFT` to the table at runtime. To keep the program and command in sync, build both objects after changing command parameters. Build the display file and program together when changing a DDS record layout.

## POSIX workstation smoke test

The same C source runs the CPU and IFS workloads on a POSIX workstation. It writes results to standard output. The 5250 interface, physical-file I/O, and native spool reporting require OS/400.

```sh
cc -std=c90 -Wall -Wextra -pedantic -O3 src/bench400.c -o /tmp/bench400-smoke
/tmp/bench400-smoke '*ALL' 1 4 /tmp
/tmp/bench400-smoke '*DISK' 1 4 /tmp '*ALL' 1 3
```

The positional arguments are mode, CPU iterations in millions, IFS size in MiB, scratch directory, CPU workload, PF size in MiB, and IFS passes. The second example keeps the PF size slot at `1` so the final `3` reaches the IFS passes argument.
