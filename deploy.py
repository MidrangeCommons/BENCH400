#!/usr/bin/env python3
"""Transfer and build BENCH400 on OS/400 using its FTP server."""

import argparse
import ftplib
import getpass
import io
import os
import subprocess
from pathlib import Path


LIBRARY = "BENCH400"
REPORT_WIDTH = 132
SOURCES = (
    ("bench400.c", "QCSRC", "BENCH400"),
    ("benchdsp.dspf", "QDDSSRC", "BENCHDSP"),
    ("strbench.cmd", "QCMDSRC", "STRBENCH"),
)


def command(ftp, cl):
    print(cl, flush=True)
    ftp.voidcmd(f"RCMD {cl}")


def ensure_object(ftp, check, create):
    try:
        ftp.voidcmd(f"RCMD {check}")
    except ftplib.error_perm:
        command(ftp, create)


def source_commit(directory):
    try:
        commit = subprocess.check_output(
            ["git", "rev-parse", "--short=7", "--verify", "HEAD"],
            cwd=directory, stderr=subprocess.DEVNULL, text=True,
        ).strip()
        changes = subprocess.check_output(
            ["git", "status", "--porcelain"],
            cwd=directory, stderr=subprocess.DEVNULL, text=True,
        )
    except (OSError, subprocess.CalledProcessError):
        return None
    return commit + "-dirty" if changes else commit


def deploy(host, user, password):
    source_dir = Path(__file__).resolve().parent / "src"
    commit = source_commit(source_dir)
    with ftplib.FTP(host, timeout=120) as ftp:
        ftp.login(user, password)
        ftp.voidcmd("SITE NAMEFMT 1")
        ensure_object(
            ftp,
            f"CHKOBJ OBJ(QSYS/{LIBRARY}) OBJTYPE(*LIB)",
            f"CRTLIB LIB({LIBRARY}) TEXT('BENCH400 benchmarks')",
        )
        for filename, source_file, member in SOURCES:
            ensure_object(
                ftp,
                f"CHKOBJ OBJ({LIBRARY}/{source_file}) OBJTYPE(*FILE)",
                f"CRTSRCPF FILE({LIBRARY}/{source_file}) RCDLEN(112)",
            )
            target = f"/QSYS.LIB/{LIBRARY}.LIB/{source_file}.FILE/{member}.MBR"
            print(f"Uploading {filename} to {source_file}({member})", flush=True)
            contents = (source_dir / filename).read_bytes()
            if filename == "bench400.c" and commit:
                contents = f'#define BENCH400_COMMIT "{commit}"\n'.encode("ascii") + contents
            reply = ftp.storlines(f"STOR {target}", io.BytesIO(contents))
            if "truncat" in reply.lower():
                raise ftplib.error_proto(reply)

        ensure_object(
            ftp,
            f"CHKOBJ OBJ({LIBRARY}/BENCHPRT) OBJTYPE(*FILE)",
            f"CRTPRTF FILE({LIBRARY}/BENCHPRT) SRCFILE(*NONE) DEVTYPE(*SCS) "
            f"PAGESIZE(66 {REPORT_WIDTH}) SPOOL(*YES) HOLD(*YES) "
            "TEXT('BENCH400 benchmark report')",
        )
        command(
            ftp,
            f"CHGPRTF FILE({LIBRARY}/BENCHPRT) PAGESIZE(*SAME {REPORT_WIDTH})",
        )
        command(
            ftp,
            f"CRTDSPF FILE({LIBRARY}/BENCHDSP) SRCFILE({LIBRARY}/QDDSSRC) "
            "SRCMBR(BENCHDSP) DFRWRT(*NO) RSTDSP(*YES) "
            "DTAQ(QTEMP/B4CANCEL) REPLACE(*YES)",
        )
        command(
            ftp,
            f"CRTBNDC PGM({LIBRARY}/BENCH400) SRCFILE({LIBRARY}/QCSRC) "
            "SRCMBR(BENCH400) SYSIFCOPT(*IFSIO) OPTIMIZE(30) "
            "REPLACE(*YES)",
        )
        command(
            ftp,
            f"CRTCMD CMD({LIBRARY}/STRBENCH) PGM({LIBRARY}/BENCH400) "
            f"SRCFILE({LIBRARY}/QCMDSRC) SRCMBR(STRBENCH) REPLACE(*YES)",
        )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", help="OS/400 host with FTP active")
    parser.add_argument("user", help="OS/400 user profile")
    args = parser.parse_args()
    password = os.environ.get("BENCH400_FTP_PASSWORD")
    if password is None:
        password = getpass.getpass(f"Password for {args.user}: ")

    try:
        deploy(args.host, args.user, password)
    except ftplib.all_errors as exc:
        parser.exit(1, f"Deployment stopped: {exc}\n")
    print("Run BENCH400/STRBENCH or CALL BENCH400/BENCH400 on the AS/400.")


if __name__ == "__main__":
    main()
