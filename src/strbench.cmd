             CMD        PROMPT('Run BENCH400 benchmark')
             PARM       KWD(MODE) TYPE(*CHAR) LEN(8) RSTD(*YES) +
                          DFT(*ALL) VALUES(*ALL *CPU *DISK *PF) +
                          PROMPT('Benchmark mode')
             PARM       KWD(CPUMIL) TYPE(*INT4) DFT(*DFT) +
                          SPCVAL((*DFT 0)) +
                          RANGE(1 1000) PROMPT('CPU iterations (millions)')
             PARM       KWD(SIZE) TYPE(*INT4) DFT(*DFT) +
                          SPCVAL((*DFT 0)) RANGE(1 256) +
                          PROMPT('Disk file size (MiB)')
             PARM       KWD(DIR) TYPE(*CHAR) LEN(256) CASE(*MIXED) +
                          DFT(*DFT) SPCVAL((*DFT)) +
                          PROMPT('IFS scratch directory')
             PARM       KWD(WORKLOAD) TYPE(*CHAR) LEN(8) RSTD(*YES) +
                          DFT(*DFT) VALUES(*DFT *ALL *INT *FLOAT) +
                          PROMPT('CPU workload')
             PARM       KWD(PFSIZE) TYPE(*INT4) DFT(*DFT) +
                          SPCVAL((*DFT 0)) RANGE(1 256) +
                          PROMPT('Physical-file size (MiB)')
             PARM       KWD(OUTPUT) TYPE(*CHAR) LEN(8) RSTD(*YES) +
                          DFT(*) VALUES(* *PRINT) PROMPT('Output')
             PARM       KWD(IFSPASSES) TYPE(*INT4) DFT(*DFT) +
                          SPCVAL((*DFT 0)) RANGE(1 100) +
                          PROMPT('IFS passes')
             PARM       KWD(PFPASSES) TYPE(*INT4) DFT(*DFT) +
                          SPCVAL((*DFT 0)) RANGE(1 100) +
                          PROMPT('Physical-file passes')
             PARM       KWD(SYSINFO) TYPE(*CHAR) LEN(4) RSTD(*YES) +
                          DFT(*YES) VALUES(*YES *NO) +
                          PROMPT('Include system information')
