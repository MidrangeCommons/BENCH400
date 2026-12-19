#ifndef __ILEC400__
#define _POSIX_C_SOURCE 200809L
#endif

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifdef __ILEC400__
#include <decimal.h>
#include <mih/mattod.h>
#include <miptrnam.h>
#include <qgygtle.h>
#include <qgyrhri.h>
#include <qgyrhrl.h>
#include <qmhrtvm.h>
#include <qmhsndpm.h>
#include <qwcrdtaa.h>
#include <qwcrneta.h>
#include <qwcrsval.h>
#include <qyaspol.h>
#include <recio.h>

#pragma linkage(QRCVDTAQ, OS)
extern void QRCVDTAQ(char *, char *, char *, char *, char *);
#endif

#if UINT_MAX != 0xffffffffU
#error BENCH400 requires a 32-bit unsigned int
#endif

#define MODE_LEN 8
#define SYSINFO_LEN 4
#define BENCH400_VERSION "0.1.0"
#ifndef BENCH400_COMMIT
#define BENCH400_COMMIT "unavailable"
#endif
#define DIR_LEN 256
#define MESSAGE_LEN 512
#define MILLION 1000000U
#define BLOCK_SIZE 65536U
#define BLOCKS_PER_MIB (1048576U / BLOCK_SIZE)
#define MAX_CPU 1000
#define MAX_SIZE 256
#define MAX_PASSES 100
#define PROGRESS_STEPS 20U
#define BENCH_CANCELLED 1

enum stage {
    STAGE_INTEGER,
    STAGE_FLOAT,
    STAGE_WRITE,
    STAGE_READ,
    STAGE_PF_WRITE,
    STAGE_PF_READ,
    STAGE_COUNT
};

struct options {
    char mode[MODE_LEN + 1];
    int cpu_millions;
    int size_mib;
    char directory[DIR_LEN + 1];
    char workload[MODE_LEN + 1];
    int pf_size_mib;
    char output[MODE_LEN + 1];
    int ifs_passes;
    int pf_passes;
    char system_info[SYSINFO_LEN + 1];
};

struct benchmark_defaults {
    int cpu_millions;
    const char *workload;
    int size_mib;
    int ifs_passes;
    const char *directory;
    int pf_size_mib;
    int pf_passes;
};

static const struct benchmark_defaults fallback_defaults = {10, "*ALL", 8, 1, "/tmp", 1, 1};

static void apply_defaults(struct options *options, const struct benchmark_defaults *defaults)
{
    if (options->cpu_millions == 0)
        options->cpu_millions = defaults->cpu_millions;
    if (strcmp(options->workload, "*DFT") == 0)
        strcpy(options->workload, defaults->workload);
    if (options->size_mib == 0)
        options->size_mib = defaults->size_mib;
    if (options->ifs_passes == 0)
        options->ifs_passes = defaults->ifs_passes;
    if (strcmp(options->directory, "*DFT") == 0)
        strcpy(options->directory, defaults->directory);
    if (options->pf_size_mib == 0)
        options->pf_size_mib = defaults->pf_size_mib;
    if (options->pf_passes == 0)
        options->pf_passes = defaults->pf_passes;
}

struct stage_result {
    double seconds;
    double rate;
    char check[24];
};

struct benchmark_results {
    struct stage_result stages[STAGE_COUNT];
    enum stage active;
    int outcome;
    char message[MESSAGE_LEN];
};

struct progress {
    int (*update)(void *, enum stage, unsigned int, const char *);
    void (*finish)(void *, enum stage, const struct stage_result *);
    void *context;
    struct benchmark_results *results;
};

static int update(const struct progress *progress, enum stage stage,
                  unsigned int percent, const char *status)
{
    if (progress != NULL)
        progress->results->active = stage;
    return progress != NULL && progress->update != NULL &&
           progress->update(progress->context, stage, percent, status)
           ? BENCH_CANCELLED : 0;
}

static unsigned int progress_batch(unsigned int total, unsigned int limit,
                                   const struct progress *progress)
{
    unsigned int batch;

    if (progress == NULL || progress->update == NULL)
        return total;
    batch = (total + PROGRESS_STEPS - 1U) / PROGRESS_STEPS;
    return batch < limit ? batch : limit;
}

static void finish(const struct progress *progress, enum stage stage,
                   double seconds, double rate, const char *check)
{
    struct stage_result *result;

    if (progress != NULL) {
        result = &progress->results->stages[stage];
        result->seconds = seconds;
        result->rate = rate;
        if (check != NULL)
            strcpy(result->check, check);
        if (progress->finish != NULL)
            progress->finish(progress->context, stage, result);
    }
}

static double now(void)
{
#ifdef __ILEC400__
    _MI_Time timestamp;
    unsigned int words[2];

    mattod(timestamp);
    memcpy(words, timestamp, sizeof(words));
    /* The big-endian MI clock stores 4096 ticks per microsecond. */
    return words[0] * 1.048576 + (words[1] >> 12) / 1000000.0;
#else
    struct timespec timestamp;

    if (clock_gettime(CLOCK_MONOTONIC, &timestamp) != 0)
        return -1.0;
    return timestamp.tv_sec + timestamp.tv_nsec / 1000000000.0;
#endif
}

static double elapsed(double start)
{
    double end = now();

    if (start < 0.0 || end <= start)
        return 0.0;
    return end - start;
}

static void report(const char *text)
{
#ifdef __ILEC400__
    int length = (int)strlen(text);
    int counter = 0;
    int error_code = 0;
    char key[4];

    QMHSNDPM("CPF9898", "QCPFMSG   QSYS      ", (char *)text,
             length, "*COMP     ", "*EXT      ", counter,
             key, &error_code);
#else
    puts(text);
#endif
}

static unsigned int xorshift32(unsigned int value)
{
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    return value;
}

static int benchmark_integer(int millions, char *message,
                             const struct progress *progress)
{
    unsigned int count = (unsigned int)millions * MILLION;
    unsigned int step = progress_batch(count, 250000U, progress);
    unsigned int checksum = 0x12345678U;
    unsigned int done = 0;
    unsigned int batch;
    unsigned int i;
    double start;
    double seconds = 0.0;
    char check[9];

    if (update(progress, STAGE_INTEGER, 0, "Running integer workload"))
        return BENCH_CANCELLED;
    while (done < count) {
        batch = count - done < step ? count - done : step;
        start = now();
        for (i = 0; i < batch; ++i)
            checksum = xorshift32(checksum);
        seconds += elapsed(start);
        done += batch;
        if (update(progress, STAGE_INTEGER, done / (count / 100U),
                   "Running integer workload"))
            return BENCH_CANCELLED;
    }

    if (seconds == 0.0) {
        strcpy(message, "BENCH400 CPU timer did not advance.");
        return -1;
    }

    sprintf(check, "%08X", checksum);
    sprintf(message, "CPU %dM in %.6f s, %.2f Miter/s, checksum %s",
            millions, seconds, millions / seconds, check);
    report(message);
    finish(progress, STAGE_INTEGER, seconds, millions / seconds, check);
    return 0;
}

static int benchmark_float(int millions, char *message,
                           const struct progress *progress)
{
    const char *status = "Running double-precision multiply-add workload";
    unsigned int count = (unsigned int)millions * MILLION;
    unsigned int step = progress_batch(count, 250000U, progress);
    unsigned int done = 0;
    unsigned int batch;
    unsigned int i;
    double a = 0.25;
    double b = 0.50;
    double c = 0.75;
    double d = 1.00;
    double start;
    double seconds = 0.0;
    char check[24];

    if (update(progress, STAGE_FLOAT, 0, status))
        return BENCH_CANCELLED;
    while (done < count) {
        batch = count - done < step ? count - done : step;
        start = now();
        /* Four independent, bounded double-precision recurrences. */
        for (i = 0; i < batch; ++i) {
            a = a * 0.99999997 + 0.00000005;
            b = b * 0.99999993 - 0.00000011;
            c = c * 0.99999989 + 0.00000017;
            d = d * 0.99999983 - 0.00000023;
        }
        seconds += elapsed(start);
        done += batch;
        if (update(progress, STAGE_FLOAT, done / (count / 100U), status))
            return BENCH_CANCELLED;
    }

    if (seconds == 0.0) {
        strcpy(message, "BENCH400 floating-point timer did not advance.");
        return -1;
    }

    /* Each iteration contains four multiplies and four adds/subtracts. */
    sprintf(check, "%.9f", a + b + c + d);
    sprintf(message, "FP %dM in %.6f s, %.2f MFLOP/s, check %s",
            millions, seconds, 8.0 * millions / seconds, check);
    report(message);
    finish(progress, STAGE_FLOAT, seconds, 8.0 * millions / seconds, check);
    return 0;
}

static int open_scratch(const char *directory, char *path)
{
    const char *separator = "/";
    unsigned long pid = (unsigned long)getpid();
    unsigned long stamp = (unsigned long)time(NULL);
    int attempt;
    int fd;

    if (directory[strlen(directory) - 1] == '/')
        separator = "";

    for (attempt = 0; attempt < 100; ++attempt) {
        sprintf(path, "%s%sbench400-%lx-%lx-%02d.tmp",
                directory, separator, pid, stamp, attempt);
        fd = open(path, O_CREAT | O_EXCL | O_RDWR, 0600);
        if (fd >= 0 || errno != EEXIST)
            return fd;
    }
    return -1;
}

static int transfer(int fd, unsigned char *buffer, unsigned int blocks,
                    int writing)
{
    unsigned int block;
    size_t offset;
    ssize_t count;

    for (block = 0; block < blocks; ++block) {
        offset = 0;
        while (offset < BLOCK_SIZE) {
            if (writing)
                count = write(fd, buffer + offset, BLOCK_SIZE - offset);
            else
                count = read(fd, buffer + offset, BLOCK_SIZE - offset);

            if (count < 0) {
                if (errno == EINTR)
                    continue;
                return -1;
            }
            if (count == 0) {
                errno = EIO;
                return -1;
            }
            offset += (size_t)count;
        }
    }
    return 0;
}

static int sync_file(int fd)
{
    int result;

    do {
        result = fsync(fd);
    } while (result < 0 && errno == EINTR);
    return result;
}

struct disk_pass {
    const struct progress *progress;
    enum stage stage;
    unsigned int index;
    unsigned int count;
};

static int update_disk_pass(const struct disk_pass *pass, unsigned int percent,
                            const char *status)
{
    char detail[72];

    if (pass->count == 1 || pass->progress == NULL || pass->progress->update == NULL)
        return update(pass->progress, pass->stage, percent, status);
    sprintf(detail, "Pass %u/%u: %.55s", pass->index + 1U, pass->count, status);
    percent = (pass->index * 100U + percent) / pass->count;
    return update(pass->progress, pass->stage, percent, detail);
}

static int timed_transfer(int fd, unsigned char *buffer, unsigned int blocks,
                          const struct disk_pass *pass, double *seconds)
{
    int writing = pass->stage == STAGE_WRITE;
    const char *status = writing ? "Writing sequential blocks"
                                 : "Reading sequential blocks";
    unsigned int step = progress_batch(blocks, 4U, pass->progress);
    unsigned int done = 0;
    unsigned int batch;
    double start;

    if (update_disk_pass(pass, 0, status))
        return BENCH_CANCELLED;
    while (done < blocks) {
        batch = blocks - done < step ? blocks - done : step;
        start = now();
        if (transfer(fd, buffer, batch, writing) < 0)
            return -1;
        *seconds += elapsed(start);
        done += batch;
        if (done == blocks && writing)
            status = "Flushing writes to disk";
        if (update_disk_pass(pass, done * (writing ? 95U : 100U) / blocks, status))
            return BENCH_CANCELLED;
    }
    return 0;
}

static int ifs_passes(int fd, unsigned char *buffer, unsigned int blocks,
                      struct disk_pass *pass, double *seconds, const char **operation)
{
    int writing = pass->stage == STAGE_WRITE;
    double start;
    int result;

    for (pass->index = 0; pass->index < pass->count; ++pass->index) {
        if (!writing || pass->index > 0) {
            if (update_disk_pass(pass, 0, writing ? "Resetting the scratch file"
                                                  : "Seeking to the start of the file"))
                return BENCH_CANCELLED;
            if (lseek(fd, 0, SEEK_SET) == (off_t)-1) {
                *operation = "seek";
                return -1;
            }
            if (writing && ftruncate(fd, 0) < 0) {
                *operation = "truncate";
                return -1;
            }
        }
        result = timed_transfer(fd, buffer, blocks, pass, seconds);
        if (result != 0) {
            if (result < 0)
                *operation = writing ? "write" : "read";
            return result;
        }
        if (writing) {
            start = now();
            if (sync_file(fd) < 0) {
                *operation = "fsync";
                return -1;
            }
            *seconds += elapsed(start);
        }
    }
    return 0;
}

static void disk_error(char *message, const char *operation,
                       const char *path, int error)
{
    sprintf(message, "BENCH400 %s failed for %s (errno %d, %.100s)",
            operation, path, error, strerror(error));
}

static int benchmark_disk(const struct options *options, char *message,
                          const struct progress *progress)
{
    unsigned char *buffer;
    unsigned int blocks = (unsigned int)options->size_mib * BLOCKS_PER_MIB;
    int total_mib = options->size_mib * options->ifs_passes;
    struct disk_pass pass;
    unsigned int pattern = 0x12345678U;
    unsigned int i;
    char path[DIR_LEN + 64];
    const char *operation = NULL;
    double write_time = 0.0;
    double read_time = 0.0;
    char write_result[100];
    int fd;
    int error = 0;
    int unlink_error;
    int result;

    pass.progress = progress;
    pass.stage = STAGE_WRITE;
    pass.index = 0;
    pass.count = (unsigned int)options->ifs_passes;
    if (update_disk_pass(&pass, 0, "Preparing scratch file"))
        return BENCH_CANCELLED;
    buffer = malloc(BLOCK_SIZE);
    if (buffer == NULL) {
        strcpy(message, "BENCH400 could not allocate the disk buffer.");
        return -1;
    }
    for (i = 0; i < BLOCK_SIZE; ++i) {
        pattern = xorshift32(pattern);
        buffer[i] = (unsigned char)(pattern >> 24);
    }

    fd = open_scratch(options->directory, path);
    if (fd < 0) {
        disk_error(message, "create", path, errno);
        free(buffer);
        return -1;
    }

    result = ifs_passes(fd, buffer, blocks, &pass, &write_time, &operation);
    if (result == 0) {
        if (write_time > 0.0) {
            sprintf(write_result,
                    "Disk sync write %d MiB in %.6f s, %.2f MiB/s",
                    total_mib, write_time, total_mib / write_time);
            finish(progress, STAGE_WRITE, write_time, total_mib / write_time, NULL);
        }
        pass.stage = STAGE_READ;
        result = ifs_passes(fd, buffer, blocks, &pass, &read_time, &operation);
    }
    if (operation != NULL)
        error = errno;

    if (close(fd) < 0 && operation == NULL) {
        operation = "close";
        error = errno;
    }
    if (unlink(path) < 0) {
        unlink_error = errno;
        if (operation != NULL) {
            disk_error(message, operation, path, error);
            report(message);
        }
        operation = "unlink";
        error = unlink_error;
    }
    free(buffer);

    if (operation != NULL) {
        disk_error(message, operation, path, error);
        return -1;
    }
    if (result == BENCH_CANCELLED)
        return result;
    if (write_time == 0.0 || read_time == 0.0) {
        strcpy(message, "BENCH400 disk timer did not advance.");
        return -1;
    }

    report(write_result);
    sprintf(message, "Disk warm read %d MiB in %.6f s, %.2f MiB/s",
            total_mib, read_time, total_mib / read_time);
    report(message);
    finish(progress, STAGE_READ, read_time, total_mib / read_time, NULL);
    return 0;
}

#ifdef __ILEC400__
#define PF_RECORD_SIZE 4096U
#define PF_FORCE_RATIO 16U
#define PF_RECORDS_PER_MIB (1048576U / PF_RECORD_SIZE)

static int physical_pass(const char *file, unsigned int records, char *record,
                         char *message, const struct disk_pass *pass, double *seconds)
{
    int writing = pass->stage == STAGE_PF_WRITE;
    unsigned int step = progress_batch(records, 16U, pass->progress);
    unsigned int done = 0;
    unsigned int end;
    double start;
    const char *operation = NULL;
    const char *status = writing ? "Writing 4 KiB database records"
                                 : "Reading 4 KiB database records";
    int error = 0;
    int cancelled = 0;
    _RFILE *fp;
    _RIOFB_T *feedback;

    if (update_disk_pass(pass, 0, writing ? "Opening physical file for append"
                                         : "Opening physical file for read"))
        return BENCH_CANCELLED;
    fp = _Ropen(file, writing ? "ar" : "rr");
    if (fp == NULL) {
        sprintf(message, "BENCH400 could not open %s (errno %d).", file, errno);
        return -1;
    }

    while (done < records) {
        end = records - done < step ? records : done + step;
        start = now();
        while (done < end) {
            feedback = writing ? _Rwrite(fp, record, PF_RECORD_SIZE)
                               : _Rreadn(fp, record, PF_RECORD_SIZE, __DFT);
            if (feedback->num_bytes != PF_RECORD_SIZE) {
                error = errno;
                operation = writing ? "write" : "read";
                break;
            }
            ++done;
        }
        *seconds += elapsed(start);
        if (operation != NULL)
            break;
        if (writing && done == records)
            status = "Closing the physical file";
        cancelled = update_disk_pass(pass, done * (writing ? 95U : 100U) / records, status);
        if (cancelled)
            break;
    }

    start = now();
    if (_Rclose(fp) != 0 && operation == NULL) {
        error = errno;
        operation = "close";
    }
    if (writing)
        *seconds += elapsed(start);
    if (operation != NULL) {
        sprintf(message, "BENCH400 could not %s %s at record %u (errno %d).",
                operation, file, done + 1U, error);
        return -1;
    }
    return cancelled ? BENCH_CANCELLED : 0;
}

static int physical_passes(const char *file, int size_mib, char *record,
                           char *message, struct disk_pass *pass)
{
    unsigned int records = (unsigned int)size_mib * PF_RECORDS_PER_MIB;
    int writing = pass->stage == STAGE_PF_WRITE;
    int total_mib = size_mib * (int)pass->count;
    double seconds = 0.0;
    char command[40];
    int result;

    for (pass->index = 0; pass->index < pass->count; ++pass->index) {
        if (writing && pass->index > 0) {
            if (update_disk_pass(pass, 0, "Clearing the physical file"))
                return BENCH_CANCELLED;
            sprintf(command, "QSYS/CLRPFM FILE(%s)", file);
            if (system(command) != 0) {
                sprintf(message, "BENCH400 could not clear %s. See DSPJOBLOG.", file);
                return -1;
            }
        }
        result = physical_pass(file, records, record, message, pass, &seconds);
        if (result != 0)
            return result;
    }
    if (seconds == 0.0) {
        strcpy(message, "BENCH400 physical-file timer did not advance.");
        return -1;
    }

    sprintf(message, "Native PF %s %d MiB in %.6f s, %.2f MiB/s",
            writing ? "forced write" : "warm read", total_mib, seconds, total_mib / seconds);
    report(message);
    finish(pass->progress, pass->stage, seconds, total_mib / seconds, NULL);
    return 0;
}

static int benchmark_pf(const struct options *options, char *message,
                        const struct progress *progress)
{
    char file[17];
    char command[120];
    char record[PF_RECORD_SIZE];
    struct disk_pass pass;
    unsigned int pattern = 0x12345678U;
    unsigned int i;
    int result;

    pass.progress = progress;
    pass.stage = STAGE_PF_WRITE;
    pass.index = 0;
    pass.count = (unsigned int)options->pf_passes;
    if (update_disk_pass(&pass, 0, "Creating a physical file in QTEMP"))
        return BENCH_CANCELLED;
    sprintf(file, "QTEMP/B4%08X", (unsigned int)time(NULL));
    sprintf(command, "QSYS/CRTPF FILE(%s) RCDLEN(%u) SIZE(*NOMAX) FRCRATIO(%u)",
            file, PF_RECORD_SIZE, PF_FORCE_RATIO);
    if (system(command) != 0) {
        sprintf(message, "BENCH400 could not create %s. See DSPJOBLOG.", file);
        return -1;
    }

    for (i = 0; i < PF_RECORD_SIZE; ++i) {
        pattern = xorshift32(pattern);
        record[i] = (char)(pattern >> 24);
    }
    result = physical_passes(file, options->pf_size_mib, record, message, &pass);
    if (result == 0) {
        pass.stage = STAGE_PF_READ;
        result = physical_passes(file, options->pf_size_mib, record, message, &pass);
    }

    sprintf(command, "QSYS/DLTF FILE(%s)", file);
    if (system(command) != 0) {
        if (result < 0)
            report(message);
        sprintf(message, "BENCH400 could not delete %s. See DSPJOBLOG.", file);
        return -1;
    }
    return result;
}
#endif

static const char *validate(const struct options *options)
{
    if (strcmp(options->output, "*") != 0 && strcmp(options->output, "*PRINT") != 0)
        return "OUTPUT must be * or *PRINT.";
    if (strcmp(options->system_info, "*YES") != 0 && strcmp(options->system_info, "*NO") != 0)
        return "SYSINFO must be *YES or *NO.";
    if (strcmp(options->mode, "*ALL") != 0 &&
        strcmp(options->mode, "*CPU") != 0 &&
        strcmp(options->mode, "*DISK") != 0 &&
        strcmp(options->mode, "*PF") != 0)
        return "BENCH400 mode must be *ALL, *CPU, *DISK or *PF.";
    if (options->cpu_millions < 1 || options->cpu_millions > MAX_CPU)
        return "CPUMIL must be 1 through 1000.";
    if (options->size_mib < 1 || options->size_mib > MAX_SIZE)
        return "SIZE must be 1 through 256 MiB.";
    if (options->pf_size_mib < 1 || options->pf_size_mib > MAX_SIZE)
        return "PFSIZE must be 1 through 256 MiB.";
    if (options->ifs_passes < 1 || options->ifs_passes > MAX_PASSES)
        return "IFSPASSES must be 1 through 100.";
    if (options->pf_passes < 1 || options->pf_passes > MAX_PASSES)
        return "PFPASSES must be 1 through 100.";
    if ((strcmp(options->mode, "*DISK") == 0 ||
         strcmp(options->mode, "*ALL") == 0) && options->directory[0] != '/')
        return "DIR must be an absolute IFS path.";
    if (strcmp(options->workload, "*ALL") != 0 &&
        strcmp(options->workload, "*INT") != 0 &&
        strcmp(options->workload, "*FLOAT") != 0)
        return "CPU workload must be *ALL, *INT or *FLOAT.";
    return NULL;
}

static unsigned int selected_stages(const struct options *options)
{
    unsigned int stages = 0;

    if (strcmp(options->mode, "*PF") == 0)
        return (1U << STAGE_PF_WRITE) | (1U << STAGE_PF_READ);

    if (strcmp(options->mode, "*DISK") != 0) {
        if (strcmp(options->workload, "*FLOAT") != 0)
            stages |= 1U << STAGE_INTEGER;
        if (strcmp(options->workload, "*INT") != 0)
            stages |= 1U << STAGE_FLOAT;
    }
    if (strcmp(options->mode, "*CPU") != 0)
        stages |= (1U << STAGE_WRITE) | (1U << STAGE_READ);
#ifdef __ILEC400__
    if (strcmp(options->mode, "*ALL") == 0)
        stages |= (1U << STAGE_PF_WRITE) | (1U << STAGE_PF_READ);
#endif
    return stages;
}

static int run(const struct options *options, unsigned int stages, char *message,
               const struct progress *progress)
{
    int result;

    if (stages & (1U << STAGE_INTEGER)) {
        result = benchmark_integer(options->cpu_millions, message, progress);
        if (result != 0)
            return result;
    }
    if (stages & (1U << STAGE_FLOAT)) {
        result = benchmark_float(options->cpu_millions, message, progress);
        if (result != 0)
            return result;
    }
    if (stages & (1U << STAGE_WRITE)) {
        result = benchmark_disk(options, message, progress);
        if (result != 0)
            return result;
    }
    if (stages & (1U << STAGE_PF_WRITE)) {
#ifdef __ILEC400__
        return benchmark_pf(options, message, progress);
#else
        strcpy(message, "The native physical-file mode requires OS/400.");
        return -1;
#endif
    }
    return 0;
}

static int number(const char *text, int max)
{
    char *end;
    long value = strtol(text, &end, 10);

    if (*end != '\0' || value < 1 || value > max)
        return 0;
    return (int)value;
}

#ifdef __ILEC400__
static void copy_cl_text(char *target, const char *source, size_t length)
{
    while (length > 0 && source[length - 1] == ' ')
        --length;
    memcpy(target, source, length);
    target[length] = '\0';
}

static int read_options(int argc, char **argv, struct options *options)
{
    if (argc < 5 || argc > 11)
        return -1;

    copy_cl_text(options->mode, argv[1], MODE_LEN);
    memcpy(&options->cpu_millions, argv[2], sizeof(options->cpu_millions));
    memcpy(&options->size_mib, argv[3], sizeof(options->size_mib));
    copy_cl_text(options->directory, argv[4], DIR_LEN);
    if (argc >= 6)
        copy_cl_text(options->workload, argv[5], MODE_LEN);
    else
        strcpy(options->workload, "*INT");
    if (argc >= 7)
        memcpy(&options->pf_size_mib, argv[6], sizeof(options->pf_size_mib));
    if (argc >= 8)
        copy_cl_text(options->output, argv[7], MODE_LEN);
    if (argc >= 9)
        memcpy(&options->ifs_passes, argv[8], sizeof(options->ifs_passes));
    if (argc >= 10)
        memcpy(&options->pf_passes, argv[9], sizeof(options->pf_passes));
    if (argc >= 11)
        copy_cl_text(options->system_info, argv[10], SYSINFO_LEN);
    if (strcmp(options->mode, "*PF") == 0 && options->size_mib != 0)
        options->pf_size_mib = options->size_mib;
    return 0;
}

#define SCREEN_WIDTH 75
#define BAR_WIDTH 66
#define DISPLAY_NORMAL 0x20
#define UI_DIR_LEN 50
#define SYSTEM_LEN 8
#define RESULTS_ROWS 11
#define STATUS_WIDTH 70
#define F3 2
#define F10 9
#define F12 11
#define ACTIVE_ROW_INDICATOR 59
#define ERROR_INDICATOR 37
#define GROUP_ROW_INDICATOR 46
#define INVITE_INDICATOR 44
#define DISK_ONLY 40
#define CPU_ONLY 41
#define HIDE_DIRECTORY 42
#define GENERIC_SETUP 43

/* Character fields in DDS record order. Indicators are passed separately. */
struct menu_panel {
    char system[SYSTEM_LEN];
    char choice[1];
    char message[SCREEN_WIDTH];
};

struct setup_input {
    char cpu[4];
    char workload[MODE_LEN];
    char size[3];
    char passes[3];
    char directory[UI_DIR_LEN];
    char pf_size[3];
    char pf_passes[3];
};

struct setup_panel {
    char system[SYSTEM_LEN];
    char benchmark[SCREEN_WIDTH];
    struct setup_input input;
    char message[SCREEN_WIDTH];
};

struct print_panel {
    char system[SYSTEM_LEN];
    char system_info[SYSINFO_LEN];
    char message[SCREEN_WIDTH];
};

struct run_panel {
    char system[SYSTEM_LEN];
    char bar[BAR_WIDTH];
    char percent[5];
    char status[STATUS_WIDTH];
    char columns[SCREEN_WIDTH];
    char rows[RESULTS_ROWS][SCREEN_WIDTH];
    char print_message[SCREEN_WIDTH];
    char detail[SCREEN_WIDTH];
    char keys[SCREEN_WIDTH];
};

struct display {
    _RFILE *file;
    _SYSindara indicators;
    struct run_panel panel;
    int stage_rows[STAGE_COUNT];
    enum stage active;
    unsigned int completed;
    unsigned int last_percent;
    int cancelled;
    int failed;
};

static const char *const stage_names[] = {
    "Integer workload",
    "Floating-point",
    "Sync write",
    "Warm read",
    "Forced write",
    "Warm read"
};

static const char *const stage_units[] = {
    "Miter/s", "MFLOP/s", "MiB/s", "MiB/s", "MiB/s", "MiB/s"
};

enum result_group {
    GROUP_NONE,
    GROUP_CPU,
    GROUP_IFS,
    GROUP_PF
};

static const enum result_group stage_groups[] = {
    GROUP_CPU, GROUP_CPU, GROUP_IFS, GROUP_IFS, GROUP_PF, GROUP_PF
};

static void field(char *target, size_t width, const char *text)
{
    size_t length = strlen(text);

    if (length > width)
        length = width;
    memcpy(target, text, length);
    memset(target + length, ' ', width - length);
}

static void system_name(char *name)
{
    struct {
        int count;
        int offset;
        char table[32];
    } receiver;
    struct {
        int provided;
        int available;
    } error_code;
    const char *attribute;
    int length;

    field(name, SYSTEM_LEN, "Unknown");
    memset(&receiver, 0, sizeof(receiver));
    error_code.provided = sizeof(error_code);
    error_code.available = 0;
    QWCRNETA(&receiver, sizeof(receiver), 1, "SYSNAME   ", &error_code);
    if (error_code.available != 0 || receiver.count != 1 ||
        receiver.offset < 8 ||
        receiver.offset > (int)sizeof(receiver) - 16 - SYSTEM_LEN)
        return;

    /* Each attribute table has a 16-byte header before its value. */
    attribute = (const char *)&receiver + receiver.offset;
    memcpy(&length, attribute + 12, sizeof(length));
    if (attribute[10] == 'C' && attribute[11] == ' ' && length == SYSTEM_LEN)
        memcpy(name, attribute + 16, SYSTEM_LEN);
}

#define REPORT_WIDTH 132
#define DETAIL_SEPARATOR 19

struct api_error {
    int provided;
    int available;
    char id[7];
    char reserved;
};

struct processor_inventory {
    Qgy_RhrlRcvrVarHdr_t *header;
    char type[5];
    char model[4];
    char feature[5];
};

static int print_line(_RFILE *printer, const char *text)
{
    char record[REPORT_WIDTH];
    size_t remaining = strlen(text);
    size_t length;

    do {
        length = remaining < sizeof(record) ? remaining : sizeof(record);
        memcpy(record, text, length);
        memset(record + length, ' ', sizeof(record) - length);
        if (_Rwrite(printer, record, sizeof(record))->num_bytes != sizeof(record))
            return -1;
        text += length;
        remaining -= length;
    } while (remaining > 0);
    return 0;
}

static int print_section(_RFILE *printer, const char *heading)
{
    return print_line(printer, "") || print_line(printer, heading);
}

static int print_banner(_RFILE *printer, const char *heading)
{
    char line[REPORT_WIDTH + 1];
    size_t length = strlen(heading);
    size_t start = (REPORT_WIDTH - length - 2) / 2;

    memset(line, '=', REPORT_WIDTH);
    line[start] = '[';
    memcpy(line + start + 1, heading, length);
    line[start + length + 1] = ']';
    line[REPORT_WIDTH] = '\0';
    return print_section(printer, line);
}

static int print_dotted_field(_RFILE *printer, size_t indent, size_t separator,
                              const char *label, const char *value)
{
    char line[REPORT_WIDTH + 1];
    size_t label_end = indent + strlen(label);
    size_t dot;

    while (*value == ' ')
        ++value;
    memset(line, ' ', indent);
    field(line + indent, separator - indent, label);
    for (dot = separator - 2; dot > label_end; dot -= 2)
        line[dot] = '.';
    line[separator] = ':';
    line[separator + 1] = ' ';
    field(line + separator + 2, REPORT_WIDTH - separator - 2, value);
    line[REPORT_WIDTH] = '\0';
    return print_line(printer, line);
}

static int print_report_field(_RFILE *printer, const char *label, const char *value)
{
    return print_dotted_field(printer, 2, 27, label, value);
}

#define SERIAL_LEN 8

static void system_serial(char *serial)
{
    struct api_error error = {sizeof(error), 0, "", 0};
    struct {
        int count;
        int offset;
        char table[sizeof(Qwc_Rsval_Sys_Value_Table_t) + SERIAL_LEN + 8];
    } receiver;
    Qwc_Rsval_Sys_Value_Table_t attribute;
    const char *data;

    serial[0] = '\0';
    memset(&receiver, 0, sizeof(receiver));
    QWCRSVAL(&receiver, sizeof(receiver), 1, "QSRLNBR   ", &error);
    if (error.available || receiver.count != 1 ||
        receiver.offset < 2 * (int)sizeof(int) ||
        receiver.offset > (int)sizeof(receiver) - (int)sizeof(attribute) - SERIAL_LEN)
        return;

    data = (const char *)&receiver + receiver.offset;
    memcpy(&attribute, data, sizeof(attribute));
    if (attribute.Type_Data == 'C' && attribute.Information_Status == ' ' &&
        attribute.Length_Data > 0 &&
        attribute.Length_Data <= SERIAL_LEN)
        copy_cl_text(serial, data + sizeof(attribute), attribute.Length_Data);
}

static int has_resource_kind(const Qgy_RHRL0100_t *resource, unsigned int flag)
{
    unsigned int kind;

    /* Last four bytes of the eight-byte Kind 3 field in RHRL0100. */
    memcpy(&kind, resource->kind + 20, sizeof(kind));
    return (kind & flag) != 0;
}

#define MEMORY_CARD 0x8000U
#define SERVICE_PROCESSOR 0x10000U
#define MAIN_PROCESSOR 0x20000U
#define CARD_ENCLOSURE 0x80000U

static void processor_details(const Qgy_RHRL0100_t *resource, Qgy_RHRI0410_t *details)
{
    struct api_error error = {sizeof(error), 0, "", 0};
    qgyUint32 length = sizeof(*details);
    char name[QGY_RSC_NAME_LEN];

    memcpy(name, resource->name, sizeof(name));
    memset(details, ' ', sizeof(*details));
    QGYRHRI((char *)details, &length, "RHRI0410", name, (char *)&error);
    if (error.available || details->bytesRet < offsetof(Qgy_RHRI0410_t, intFeat))
        memset(details, ' ', sizeof(*details));
}

static const Qgy_RHRL0100_t *processor_resource(const struct processor_inventory *inventory,
                                               unsigned int index)
{
    const char *entries = (const char *)(inventory->header + 1);

    return (const Qgy_RHRL0100_t *)(entries + index * inventory->header->rscEntryLen);
}

static void collect_processors(struct processor_inventory *inventory, int include_feature)
{
    struct api_error error = {sizeof(error), 0, "", 0};
    Qgy_RhrlRcvrVarHdr_t probe;
    Qgy_RhrlRcvrVarHdr_t *list;
    const Qgy_RHRL0100_t *resource;
    Qgy_RHRI0410_t details;
    qgyUint32 length = sizeof(probe);
    qgyUint32 category = QGY_CAT_PRC;
    unsigned int i;

    memset(inventory, 0, sizeof(*inventory));
    memset(&probe, 0, sizeof(probe));
    QGYRHRL((char *)&probe, &length, "RHRL0100", &category, (char *)&error);
    if (error.available || probe.bytesAvail < sizeof(probe))
        return;
    length = probe.bytesAvail;
    list = malloc(length);
    if (list == NULL)
        return;
    memset(list, 0, sizeof(*list));
    QGYRHRL((char *)list, &length, "RHRL0100", &category, (char *)&error);
    if (error.available || list->bytesRet < sizeof(*list) || list->bytesRet > length ||
        list->bytesAvail > length || list->rscEntryLen < sizeof(Qgy_RHRL0100_t) ||
        list->numRscRet > (list->bytesRet - sizeof(*list)) / list->rscEntryLen) {
        free(list);
        return;
    }

    inventory->header = list;
    for (i = 0; i < list->numRscRet; ++i) {
        resource = processor_resource(inventory, i);
        if (has_resource_kind(resource, CARD_ENCLOSURE)) {
            copy_cl_text(inventory->type, resource->type, sizeof(resource->type));
            copy_cl_text(inventory->model, resource->modl, sizeof(resource->modl));
            if (include_feature) {
                processor_details(resource, &details);
                copy_cl_text(inventory->feature, details.procFeat, sizeof(details.procFeat));
                if (inventory->feature[0] == '\0')
                    copy_cl_text(inventory->feature, details.sysFeat, sizeof(details.sysFeat));
            }
            break;
        }
    }
}

static const struct {
    const char *type;
    const char *model;
    struct benchmark_defaults values;
} model_defaults[] = {
    {"9401", "150", {10, "*INT", 8, 16, "/tmp", 1, 10}}
};

static const struct benchmark_defaults *defaults_for_system(void)
{
    struct processor_inventory inventory;
    size_t i;

    collect_processors(&inventory, 0);
    free(inventory.header);
    for (i = 0; i < sizeof(model_defaults) / sizeof(model_defaults[0]); ++i) {
        if (strcmp(model_defaults[i].type, inventory.type) == 0 &&
            strcmp(model_defaults[i].model, inventory.model) == 0)
            return &model_defaults[i].values;
    }
    return &fallback_defaults;
}

static int print_system_identity(_RFILE *printer, const struct processor_inventory *inventory)
{
    char name[SYSTEM_LEN + 1];
    char serial[SERIAL_LEN + 1];
    char machine[sizeof(inventory->type) + sizeof(inventory->model)];

    system_name(name);
    name[SYSTEM_LEN] = '\0';
    system_serial(serial);
    sprintf(machine, "%s %s", inventory->type, inventory->model);
    return print_section(printer, "System") ||
           print_report_field(printer, "Name", name) ||
           print_report_field(printer, "Serial", serial[0] ? serial : "Unavailable") ||
           print_report_field(printer, "Machine type",
                              inventory->type[0] ? machine : "Unavailable");
}

static int print_operating_system(_RFILE *printer)
{
    struct api_error error = {sizeof(error), 0, "", 0};
    struct {
        Qwc_Rdtaa_Data_Returned_t header;
        char data[29];
    } software;
    char release[sizeof("Unavailable")];
    char language[24];

    if (print_line(printer, "") || print_section(printer, "Operating System"))
        return -1;
    QWCRDTAA(&software, sizeof(software), "QSS1MRI   QUSRSYS   ", 1, 29, &error);
    if (error.available || software.header.Length_Value_Returned < (int)sizeof(software.data)) {
        strcpy(release, "Unavailable");
        strcpy(language, "Unavailable");
    } else {
        copy_cl_text(release, software.data, 6);
        sprintf(language, "NLV %.4s%s", software.data + 25,
                memcmp(software.data + 25, "2924", 4) == 0 ? " (English)" : "");
    }
    return print_report_field(printer, "OS release", release) ||
           print_report_field(printer, "Primary OS language", language);
}

static int print_inventory_card(_RFILE *printer, const Qgy_RHRL0100_t *resource,
                                const Qgy_RHRI0410_t *details, const char *label,
                                const char *value, const char *feature)
{
    enum { indent = 6 };
    char name[sizeof(resource->name) + 1];
    char part[sizeof(details->part) + 1];
    char line[REPORT_WIDTH + 1];

    copy_cl_text(name, resource->name, sizeof(resource->name));
    copy_cl_text(part, details->part, sizeof(details->part));
    sprintf(line, "    %s - %.50s", name, resource->des);
    return print_line(printer, line) ||
           print_dotted_field(printer, indent, DETAIL_SEPARATOR, label, value) ||
           print_dotted_field(printer, indent, DETAIL_SEPARATOR, "Part", part) ||
           print_dotted_field(printer, indent, DETAIL_SEPARATOR, "Feature",
                              feature[0] ? feature : "unavailable");
}

static int print_processor_cards(_RFILE *printer, const struct processor_inventory *inventory,
                                 int memory)
{
    const Qgy_RHRL0100_t *resource;
    Qgy_RHRI0410_t details;
    char type_model[sizeof(resource->type) + sizeof(resource->modl) + 2];
    char slot[QGY_RSC_CRDPOS_LEN + 1];
    char feature[QGY_RSC_PRCFEAT_LEN + 1];
    const char *catalog;
    unsigned int i;
    int found = 0;

    if (print_section(printer, memory ? "  Main Storage:" : "  Processor configuration:"))
        return -1;
    if (inventory->header == NULL)
        return print_line(printer, "    Inventory unavailable");
    for (i = 0; i < inventory->header->numRscRet; ++i) {
        resource = processor_resource(inventory, i);
        if (resource->stat == '3' ||
            !has_resource_kind(resource, memory ? MEMORY_CARD : MAIN_PROCESSOR | SERVICE_PROCESSOR))
            continue;
        found = 1;
        processor_details(resource, &details);
        if (!memory) {
            copy_cl_text(feature, details.procFeat, sizeof(details.procFeat));
            if (feature[0] == '\0' && has_resource_kind(resource, MAIN_PROCESSOR) &&
                strncmp(resource->type, inventory->feature, sizeof(resource->type)) == 0)
                strcpy(feature, inventory->feature);
            sprintf(type_model, "%.4s-%.3s", resource->type, resource->modl);
            if (print_inventory_card(printer, resource, &details,
                                     "Type-model", type_model, feature))
                return -1;
            continue;
        }
        copy_cl_text(slot, details.crdPos, sizeof(details.crdPos));
        catalog = "unavailable";
        if (strcmp(inventory->type, "9401") == 0 && strcmp(inventory->model, "150") == 0) {
            /* The IBM Model 150 catalog identifies these memory options by size. */
            if (strncmp(resource->des, "64MB ", 5) == 0)
                catalog = "#3110 (catalog)";
            else if (strncmp(resource->des, "32MB ", 5) == 0)
                catalog = "#3182 (catalog)";
        }
        if (print_inventory_card(printer, resource, &details, "Slot", slot, catalog))
            return -1;
    }
    return found ? 0 : print_line(printer, "    No resources reported");
}

#define PRODUCT_ID_LEN 7
#define SOFTWARE_RELEASE_LEN 6
#define PTF_ID_LEN 7
#define PRODUCT_DESCRIPTION_LEN 132

static const char ptf_statuses[] = {'P', 'T', 'S'};
static const char *const ptf_status_names[] = {"Permanent", "Temporary", "Superseded"};

struct ptf_group {
    char (*ids)[PTF_ID_LEN];
    unsigned int count;
    unsigned int capacity;
};

struct software_product {
    struct software_product *next;
    char id[PRODUCT_ID_LEN + 1];
    char release[SOFTWARE_RELEASE_LEN + 1];
    char description[PRODUCT_DESCRIPTION_LEN + 1];
    struct ptf_group ptfs[sizeof(ptf_statuses)];
};

/* DSPSFWRSC's QARZLCGD record format in QSYS/QARZLCOF. */
struct software_resource_record {
    char display_header[55];
    char product[PRODUCT_ID_LEN];
    char load_fields[9];
    char option[4];
    char version_prefix[2];
    char release[SOFTWARE_RELEASE_LEN];
    char resource_fields[184];
    char message_id[7];
    char message_file[20];
};

/* DSPPTF's QSCPTF record format in QSYS/QADSPPTF. */
struct ptf_record {
    char identity[50];
    char product[PRODUCT_ID_LEN];
    char id[PTF_ID_LEN];
    char fields_to_status[158];
    char status;
    char fields_to_release[18];
    char release[SOFTWARE_RELEASE_LEN];
};

static struct software_product *software_product(struct software_product **products,
                                                 const char *id, const char *release)
{
    while (*products != NULL) {
        if (memcmp((*products)->id, id, PRODUCT_ID_LEN) == 0 &&
            memcmp((*products)->release, release, SOFTWARE_RELEASE_LEN) == 0)
            return *products;
        products = &(*products)->next;
    }
    *products = calloc(1, sizeof(**products));
    if (*products != NULL) {
        memcpy((*products)->id, id, PRODUCT_ID_LEN);
        memcpy((*products)->release, release, SOFTWARE_RELEASE_LEN);
    }
    return *products;
}

static void product_description(struct software_product *product,
                                struct software_resource_record *record)
{
    struct api_error error = {sizeof(error), 0, "", 0};
    struct {
        Qmh_Rtvm_RTVM0100_t header;
        char text[PRODUCT_DESCRIPTION_LEN];
    } message;
    int length;

    QMHRTVM(&message, sizeof(message), "RTVM0100", record->message_id,
             record->message_file, "", 0, "*NO       ", "*NO       ", &error);
    if (error.available != 0)
        return;
    length = message.header.Length_Message_Returned;
    if (length > 0 && length <= (int)sizeof(message.text))
        copy_cl_text(product->description, message.text, length);
}

static int read_software_products(_RFILE *file, struct software_product **products)
{
    struct software_resource_record record;
    struct software_product *product;
    long length;

    for (;;) {
        errno = 0;
        length = _Rreadn(file, &record, sizeof(record), __DFT)->num_bytes;
        if (length <= 0)
            return errno == 0 ? 0 : -1;
        if (length != sizeof(record))
            return -1;
        product = software_product(products, record.product, record.release);
        if (product == NULL)
            return -1;
        if (product->description[0] == '\0' && record.message_id[0] != ' ' &&
            memcmp(record.option, "0000", sizeof(record.option)) == 0)
            product_description(product, &record);
    }
}

static int append_ptf(struct ptf_group *group, const char *id)
{
    char (*ids)[PTF_ID_LEN];
    unsigned int capacity;

    if (group->count == group->capacity) {
        if (group->capacity > UINT_MAX / (2U * sizeof(*group->ids)))
            return -1;
        capacity = group->capacity ? 2U * group->capacity : 16U;
        ids = realloc(group->ids, capacity * sizeof(*ids));
        if (ids == NULL)
            return -1;
        group->ids = ids;
        group->capacity = capacity;
    }
    memcpy(group->ids[group->count++], id, PTF_ID_LEN);
    return 0;
}

static int read_software_ptfs(_RFILE *file, struct software_product **products)
{
    struct ptf_record record;
    struct software_product *product;
    const char *status;
    long length;

    for (;;) {
        errno = 0;
        length = _Rreadn(file, &record, sizeof(record), __DFT)->num_bytes;
        if (length <= 0)
            return errno == 0 ? 0 : -1;
        if (length != sizeof(record))
            return -1;
        status = memchr(ptf_statuses, record.status, sizeof(ptf_statuses));
        if (status != NULL) {
            product = software_product(products, record.product, record.release);
            if (product == NULL ||
                append_ptf(&product->ptfs[status - ptf_statuses], record.id) != 0)
                return -1;
        }
    }
}

static int collect_software(struct software_product **products,
                            const char *command_name, const char *prefix,
                            int (*read_inventory)(_RFILE *, struct software_product **))
{
    char file[17];
    char command[128];
    _RFILE *inventory;
    int result = -1;

    sprintf(file, "QTEMP/%s%08X", prefix, (unsigned int)time(NULL));
    sprintf(command, "%s OUTPUT(*OUTFILE) OUTFILE(%s)", command_name, file);
    if (system(command) != 0)
        return -1;
    inventory = _Ropen(file, "rr");
    if (inventory != NULL) {
        result = read_inventory(inventory, products);
        _Rclose(inventory);
    }
    sprintf(command, "QSYS/DLTF FILE(%s)", file);
    system(command);
    return result;
}

static int print_ptf_group(_RFILE *printer, const char *name, const struct ptf_group *group)
{
    enum { indent = 10, ids_per_line = 8 };
    char line[REPORT_WIDTH + 1];
    unsigned int i;
    unsigned int j;
    int used;

    if (group->count == 0)
        return 0;
    sprintf(line, "        %s (%u)", name, group->count);
    if (print_line(printer, line))
        return -1;
    for (i = 0; i < group->count; i = j) {
        memset(line, ' ', indent);
        used = indent;
        for (j = i; j < group->count && j - i < ids_per_line; ++j)
            used += sprintf(line + used, "%.7s ", group->ids[j]);
        if (print_line(printer, line))
            return -1;
    }
    return 0;
}

static int print_product_heading(_RFILE *printer, const char *heading)
{
    char line[REPORT_WIDTH + 1];
    int indent = 0;
    size_t width;
    size_t length;

    if (print_line(printer, ""))
        return -1;
    do {
        width = REPORT_WIDTH - indent;
        length = strlen(heading);
        if (length > width) {
            length = width;
            while (length > 0 && (heading[length] != ' ' ||
                                  strcmp(heading + length, " :") == 0))
                --length;
            if (length == 0)
                length = width;
        }
        sprintf(line, "%*s%.*s", indent, "", (int)length, heading);
        if (print_line(printer, line))
            return -1;
        heading += length;
        while (*heading == ' ')
            ++heading;
        indent = 6;
    } while (*heading);
    return 0;
}

static int print_software_product(_RFILE *printer, const struct software_product *product,
                                  int ptfs_available)
{
    char line[PRODUCT_DESCRIPTION_LEN + 64];
    unsigned int version;
    unsigned int release;
    unsigned int total = 0;
    char modification;
    size_t i;

    sprintf(line, "    %s - %s%s%s :", product->id, product->release,
            product->description[0] ? " - " : "", product->description);
    if (print_product_heading(printer, line))
        return -1;
    sprintf(line, "      Product ID: %s", product->id);
    if (print_line(printer, line))
        return -1;
    if (sscanf(product->release, "%2u%2u0%c", &version, &release, &modification) == 3)
        sprintf(line, "      Release: V%uR%uM%c", version, release, modification);
    else
        sprintf(line, "      Release: %s", product->release);
    if (print_line(printer, line))
        return -1;
    if (!ptfs_available)
        return 0;

    for (i = 0; i < sizeof(ptf_statuses); ++i)
        total += product->ptfs[i].count;
    sprintf(line, "      Installed PTFs (%u)", total);
    if (print_line(printer, line))
        return -1;
    for (i = 0; i < sizeof(ptf_statuses); ++i) {
        if (print_ptf_group(printer, ptf_status_names[i], &product->ptfs[i]))
            return -1;
    }
    return 0;
}

static int print_installed_software(_RFILE *printer)
{
    struct software_product *products = NULL;
    struct software_product *product;
    int products_available;
    int ptfs_available;
    int result = 0;
    size_t i;

    if (print_section(printer, "  Installed Products and PTFs"))
        return -1;
    products_available = collect_software(&products, "QSYS/DSPSFWRSC", "BS",
                                          read_software_products) == 0;
    ptfs_available = collect_software(&products, "QSYS/DSPPTF LICPGM(*ALL) SELECT(*ALL)",
                                      "BP", read_software_ptfs) == 0;
    if (!products_available)
        result = print_line(printer, "    Product inventory unavailable or incomplete");
    if (!result && !ptfs_available)
        result = print_line(printer, "    PTF inventory unavailable or incomplete");
    if (!result && products == NULL && products_available && ptfs_available)
        result = print_line(printer, "    No installed products or PTFs reported");
    while (products != NULL) {
        product = products;
        products = product->next;
        if (!result)
            result = print_software_product(printer, product, ptfs_available);
        for (i = 0; i < sizeof(ptf_statuses); ++i)
            free(product->ptfs[i].ids);
        free(product);
    }
    return result;
}

#pragma datamodel(p128)
typedef void open_asp_list(void *, int *, void *, int *, int *, void *, char *, void *);
typedef void get_asp_record(void *, int, char *, void *, int, int, void *);
typedef void close_asp_list(char *, void *);
#pragma linkage(open_asp_list,OS,nowiden)
#pragma linkage(get_asp_record,OS,nowiden)
#pragma linkage(close_asp_list,OS,nowiden)
#pragma datamodel(pop)

struct disk_apis {
    open_asp_list *open;
    get_asp_record *get;
    close_asp_list *close;
};

static int open_disks(const struct disk_apis *apis, YASP_List_Information_t *list,
                      char *format, int asp)
{
    struct api_error error = {sizeof(error), 0, "", 0};
    int filter[] = {16, 1, 4, 0};
    int length = 0;
    int synchronous = -1;
    int filters = 1;
    char unused;

    filter[3] = asp;
    memset(list, 0, sizeof(*list));
    apis->open(&unused, &length, list, &synchronous, &filters, filter, format, &error);
    return error.available == 0;
}

static int read_disk_record(const struct disk_apis *apis, YASP_List_Information_t *list,
                            int row, void *target, size_t size)
{
    struct api_error error = {sizeof(error), 0, "", 0};
    Qgy_Gtle_ListInfo_t received;
    char buffer[512];

    memset(&received, 0, sizeof(received));
    apis->get(buffer, sizeof(buffer), list->Request_Handle, &received, 1, row, &error);
    if (error.available || received.Records_Returned != 1 ||
        received.Record_Length < size || received.Record_Length > sizeof(buffer))
        return 0;
    memcpy(target, buffer, size);
    return 1;
}

static int print_storage_capacity(_RFILE *printer, size_t indent, int capacity, int available)
{
    char summary[REPORT_WIDTH + 1];
    int used;
    int used_percent;

    if (capacity > 0 && available >= 0 && available <= capacity) {
        used = capacity - available;
        used_percent = (int)(100.0 * used / capacity + 0.5);
        sprintf(summary, "Total: %d MB | Available: %d MB (%d %%) | Used: %d MB (%d %%)",
                capacity, available, 100 - used_percent, used, used_percent);
    } else {
        sprintf(summary, "Total: %d MB | Available: %d MB | Used: unavailable",
                capacity, available);
    }
    return print_dotted_field(printer, indent, DETAIL_SEPARATOR, "Capacity", summary);
}

static int print_disk(_RFILE *printer, const YASP0300_t *disk)
{
    enum { indent = 6 };
    char type[sizeof(disk->Type) + 1];
    char model[sizeof(disk->Model) + 1];
    char type_model[sizeof(disk->Type) + sizeof(disk->Model) + 2];
    char resource[sizeof(disk->Resource) + 1];
    char serial[sizeof(disk->Serial_Num) + 1];
    char feature[sizeof(disk->Type) + 2];
    char line[REPORT_WIDTH + 1];

    copy_cl_text(type, disk->Type, sizeof(disk->Type));
    copy_cl_text(model, disk->Model, sizeof(disk->Model));
    if (strlen(model) == 4 && model[0] == '0')
        memmove(model, model + 1, 4);
    copy_cl_text(resource, disk->Resource, sizeof(disk->Resource));
    copy_cl_text(serial, disk->Serial_Num, sizeof(disk->Serial_Num));
    sprintf(type_model, "%s-%s", type, model);
    sprintf(feature, "#%s", type);
    sprintf(line, "    %s", resource[0] ? resource : "Unknown disk");
    return print_line(printer, line) ||
           print_dotted_field(printer, indent, DETAIL_SEPARATOR, "Type-model", type_model) ||
           print_dotted_field(printer, indent, DETAIL_SEPARATOR, "Serial", serial) ||
           print_storage_capacity(printer, indent, disk->Total, disk->Available) ||
           print_dotted_field(printer, indent, DETAIL_SEPARATOR, "Feature",
                              type[0] ? feature : "unavailable");
}

static int print_asp_disks(_RFILE *printer, const struct disk_apis *apis, int asp)
{
    struct api_error error = {sizeof(error), 0, "", 0};
    YASP_List_Information_t list;
    YASP0300_t disk;
    int result = 0;
    int row;

    if (!open_disks(apis, &list, "YASP0300", asp))
        return print_line(printer, "    Disk inventory unavailable");
    if (asp == 0 && list.Total_Records > 0)
        result = print_section(printer, "  Unassigned disks");
    for (row = 1; row <= list.Total_Records && result == 0; ++row) {
        if (!read_disk_record(apis, &list, row, &disk, sizeof(disk))) {
            result = print_line(printer, "    Disk inventory incomplete");
            break;
        }
        result = print_disk(printer, &disk);
    }
    apis->close(list.Request_Handle, &error);
    return result;
}

static int print_dasd(_RFILE *printer)
{
    struct api_error error = {sizeof(error), 0, "", 0};
    struct disk_apis apis;
    YASP_List_Information_t list;
    YASP0200_t asp;
    char line[REPORT_WIDTH + 1];
    int result = 0;
    int row;

    if (print_line(printer, "") || print_section(printer, "DASD"))
        return -1;
    if (system("QSYS/CHKOBJ OBJ(QGY/QYASPOL) OBJTYPE(*PGM) AUT(*USE)") != 0 ||
        system("QSYS/CHKOBJ OBJ(QGY/QGYGTLE) OBJTYPE(*PGM) AUT(*USE)") != 0 ||
        system("QSYS/CHKOBJ OBJ(QGY/QGYCLST) OBJTYPE(*PGM) AUT(*USE)") != 0)
        return print_line(printer, "  ASP inventory unavailable (see DSPJOBLOG)");
    apis.open = rslvsp(_Program, "QYASPOL", "QGY", _AUTH_POINTER);
    apis.get = rslvsp(_Program, "QGYGTLE", "QGY", _AUTH_POINTER);
    apis.close = rslvsp(_Program, "QGYCLST", "QGY", _AUTH_POINTER);
    if (!open_disks(&apis, &list, "YASP0200", -1))
        return print_line(printer, "  ASP inventory unavailable");
    for (row = 1; row <= list.Total_Records && result == 0; ++row) {
        if (!read_disk_record(&apis, &list, row, &asp, sizeof(asp))) {
            result = print_line(printer, "  ASP inventory incomplete");
            break;
        }
        sprintf(line, "  ASP %d%s:", asp.Number, asp.Number == 1 ? " (System)" : "");
        result = (row == 1 ? print_line(printer, line) : print_section(printer, line)) ||
                 print_storage_capacity(printer, 4, asp.Total, asp.Avail) ||
                 print_asp_disks(printer, &apis, asp.Number);
    }
    apis.close(list.Request_Handle, &error);
    return result || print_asp_disks(printer, &apis, 0);
}

static int print_machine_information(_RFILE *printer)
{
    struct processor_inventory inventory;
    int result;

    collect_processors(&inventory, 1);
    result = print_system_identity(printer, &inventory) ||
             print_processor_cards(printer, &inventory, 0) ||
             print_processor_cards(printer, &inventory, 1) ||
             print_operating_system(printer) ||
             print_installed_software(printer) || print_dasd(printer);
    free(inventory.header);
    return result;
}

static int print_configuration(_RFILE *printer, const struct options *options)
{
    const char number_format[] = "      %-23s%d";
    const char text_format[] = "      %-23s%s";
    unsigned int selected = selected_stages(options);
    int ifs = (selected & (1U << STAGE_WRITE)) != 0;
    int pf = (selected & (1U << STAGE_PF_WRITE)) != 0;
    char line[MESSAGE_LEN];

    sprintf(line, "  %-27s%s", "Mode", options->mode);
    if (print_section(printer, "Benchmark configuration") || print_line(printer, line))
        return -1;

    if (selected & ((1U << STAGE_INTEGER) | (1U << STAGE_FLOAT))) {
        sprintf(line, number_format, "Iterations (millions)", options->cpu_millions);
        if (print_section(printer, "  CPU") || print_line(printer, line))
            return -1;
        sprintf(line, text_format, "Workload", options->workload);
        if (print_line(printer, line))
            return -1;
    }

    if ((ifs || pf) && print_section(printer, "  Disk"))
        return -1;
    if (ifs) {
        sprintf(line, number_format, "File size (MiB)", options->size_mib);
        if (print_line(printer, "    IFS") || print_line(printer, line))
            return -1;
        sprintf(line, number_format, "Passes", options->ifs_passes);
        if (print_line(printer, line))
            return -1;
        sprintf(line, text_format, "IFS scratch directory", options->directory);
        if (print_line(printer, line))
            return -1;
    }
    if (pf) {
        sprintf(line, number_format, "File size (MiB)", options->pf_size_mib);
        if ((ifs && print_line(printer, "")) || print_line(printer, "    PF") ||
            print_line(printer, line))
            return -1;
        sprintf(line, number_format, "Passes", options->pf_passes);
        if (print_line(printer, line))
            return -1;
    }
    return 0;
}

static const char *run_status(int outcome)
{
    if (outcome == 0)
        return "Complete";
    if (outcome == BENCH_CANCELLED)
        return "Canceled";
    return "Failed";
}

static int print_results(_RFILE *printer, const struct options *options,
                         const struct benchmark_results *results)
{
    const char border[] =
        "+------------------+----------+-----------------+-------------+--------------+";
    const char row_format[] = "| %-16s | %-8s | %15s | %11s | %-12s |";
    char line[MESSAGE_LEN];
    char heading[32];
    char rate[32];
    char seconds[32];
    const char *status;
    const struct stage_result *value;
    unsigned int selected = selected_stages(options);
    enum result_group group = GROUP_NONE;
    enum stage stage;

    sprintf(line, "  Status %s", run_status(results->outcome));
    if (print_line(printer, line))
        return -1;
    if (results->outcome < 0 && print_line(printer, results->message))
        return -1;
    sprintf(line, row_format, "Workload", "Status", "Rate", "Elapsed s", "Check");
    if (print_line(printer, "") || print_line(printer, border) || print_line(printer, line))
        return -1;

    for (stage = STAGE_INTEGER; stage < STAGE_COUNT; ++stage) {
        if (!(selected & (1U << stage)))
            continue;
        if (group != stage_groups[stage]) {
            group = stage_groups[stage];
            if (group == GROUP_CPU) {
                sprintf(heading, "CPU [%dM per workload]", options->cpu_millions);
            } else if (group == GROUP_IFS) {
                sprintf(heading, "Disk (IFS) [%d MiB]", options->size_mib);
            } else {
                sprintf(heading, "Disk (PF) [%d MiB]", options->pf_size_mib);
            }
            sprintf(line, "| %-74s |", heading);
            if (print_line(printer, border) || print_line(printer, line))
                return -1;
        }

        value = &results->stages[stage];
        rate[0] = seconds[0] = '\0';
        status = "Skipped";
        if (value->seconds > 0.0) {
            status = "Complete";
            sprintf(rate, "%.2f %s", value->rate, stage_units[stage]);
            if (strlen(rate) > 15)
                sprintf(rate, "%.2g %s", value->rate, stage_units[stage]);
            sprintf(seconds, "%.6f", value->seconds);
            if (strlen(seconds) > 11)
                sprintf(seconds, "%.6g", value->seconds);
        } else if (stage == results->active) {
            status = run_status(results->outcome);
        }
        sprintf(line, row_format, stage_names[stage], status, rate, seconds, value->check);
        if (print_line(printer, line))
            return -1;
    }
    return print_line(printer, border);
}

static int print_report(const struct options *options,
                        const struct benchmark_results *results, char *message)
{
    _RFILE *printer;
    char mode[24];
    const char *operation = "open";
    int include_system = strcmp(options->system_info, "*YES") == 0;
    int error;

    sprintf(mode, "wr,lrecl=%d", REPORT_WIDTH);
    printer = _Ropen("BENCH400/BENCHPRT", mode);
    if (printer != NULL) {
        operation = NULL;
        if (print_line(printer, "BENCH400 Benchmark Report") ||
            print_line(printer, "BENCH400 - version " BENCH400_VERSION
                       " - commit " BENCH400_COMMIT) ||
            print_configuration(printer, options) ||
            print_banner(printer, "Benchmark results") ||
            print_results(printer, options, results) ||
            (include_system &&
             (print_banner(printer, "System information") || print_machine_information(printer)))) {
            operation = "write";
            error = errno;
        }
        if (_Rclose(printer) != 0 && operation == NULL) {
            operation = "close";
            error = errno;
        }
    } else {
        error = errno;
    }
    if (operation != NULL) {
        sprintf(message, "BENCH400 could not %s BENCHPRT (errno %d).", operation, error);
        return -1;
    }
    strcpy(message, "Report spooled as BENCHPRT. Use WRKSPLF to view it.");
    return 0;
}

static int run_printed(const struct options *options, char *message)
{
    struct benchmark_results results;
    struct progress progress;
    int printed;

    memset(&results, 0, sizeof(results));
    memset(&progress, 0, sizeof(progress));
    progress.results = &results;
    results.outcome = run(options, selected_stages(options), results.message, &progress);
    printed = print_report(options, &results, message);
    if (results.outcome != 0) {
        report(message);
        strcpy(message, results.message);
        return results.outcome;
    }
    if (printed == 0)
        report(message);
    return printed;
}

static void table_row(char *target, const char *workload, const char *status,
                      const char *rate, const char *seconds, const char *check)
{
    char line[SCREEN_WIDTH + 1];

    sprintf(line, "%-20.20s | %-8.8s | %14.14s | %9.9s | %-12.12s",
            workload, status, rate, seconds, check);
    memcpy(target, line, SCREEN_WIDTH);
}

static void draw_stage(struct display *display, enum stage stage,
                       const char *mark, const char *status,
                       const struct stage_result *result)
{
    char workload[21];
    char rate[32] = "";
    char seconds[24] = "";
    const char *check = "";

    sprintf(workload, "%s  %s", mark, stage_names[stage]);
    if (result != NULL) {
        sprintf(rate, "%.2f %s", result->rate, stage_units[stage]);
        if (strlen(rate) > 14)
            sprintf(rate, "%.0e %s", result->rate, stage_units[stage]);
        sprintf(seconds, "%.6g", result->seconds);
        if (strlen(seconds) > 9)
            sprintf(seconds, "%.4g", result->seconds);
        check = result->check;
    }
    table_row(display->panel.rows[display->stage_rows[stage]],
              workload, status, rate, seconds, check);
}

static void draw_progress(struct display *display, unsigned int percent)
{
    unsigned int filled = percent * BAR_WIDTH / 100U;
    char label[6];

    memset(display->panel.bar, ' ', BAR_WIDTH);
    /* The DDS field starts in reverse image. Reset it at the fill edge. */
    if (filled < BAR_WIDTH)
        display->panel.bar[filled] = DISPLAY_NORMAL;
    sprintf(label, "%u%%", percent);
    field(display->panel.percent, sizeof(display->panel.percent), label);
}

static int take_screen_event(void)
{
    char event[80];
    decimal(5,0) length = (decimal(5,0))sizeof(event);
    decimal(5,0) wait = (decimal(5,0))0;

    QRCVDTAQ("B4CANCEL  ", "QTEMP     ", (char *)&length, event, (char *)&wait);
    return length != 0;
}

static int poll_run_input(struct display *display)
{
    _SYSindara saved;
    _RIOFB_T *feedback;
    char empty[1];

    if (!take_screen_event())
        return 0;

    /* A display read sets response indicators in the same area used by writes. */
    memcpy(saved, display->indicators, sizeof(saved));
    display->indicators[F3] = '0';
    display->indicators[F12] = '0';
    feedback = _Rreadn(display->file, empty, sizeof(empty), __DFT);
    if (display->indicators[F12] == '1')
        display->cancelled = 1;
    else if (feedback->num_bytes < 0 && display->indicators[F3] != '1')
        display->failed = 1;
    memcpy(display->indicators, saved, sizeof(saved));
    return 1;
}

static void write_run(struct display *display)
{
    if (display->failed)
        return;
    if (_Rwrite(display->file, &display->panel, sizeof(display->panel))->num_bytes >= 0)
        return;

    /* Input can arrive between a poll and an output that replaces the invite. */
    if (!poll_run_input(display) || display->failed) {
        display->failed = 1;
        return;
    }
    if (display->cancelled && display->indicators[INVITE_INDICATOR] == '1')
        return;
    if (_Rwrite(display->file, &display->panel, sizeof(display->panel))->num_bytes < 0)
        display->failed = 1;
}

static int display_update(void *context, enum stage stage,
                          unsigned int percent, const char *status)
{
    struct display *display = context;
    char label[STATUS_WIDTH];
    int input = poll_run_input(display);

    if (display->cancelled || display->failed)
        return 1;
    field(label, sizeof(label), status);
    if (!input && stage == display->active && percent == display->last_percent &&
        memcmp(label, display->panel.status, sizeof(label)) == 0)
        return 0;

    display->indicators[ACTIVE_ROW_INDICATOR + display->stage_rows[display->active]] = '0';
    display->active = stage;
    display->last_percent = percent;
    display->indicators[ACTIVE_ROW_INDICATOR + display->stage_rows[stage]] = '1';
    draw_stage(display, stage, ">>", "Running", NULL);
    draw_progress(display, percent);
    memcpy(display->panel.status, label, sizeof(label));
    write_run(display);
    return display->cancelled || display->failed;
}

static void display_finish(void *context, enum stage stage,
                           const struct stage_result *result)
{
    struct display *display = context;
    int row = display->stage_rows[stage];

    display->completed |= 1U << stage;
    display->indicators[ACTIVE_ROW_INDICATOR + row] = '0';
    draw_stage(display, stage, "  ", "Complete", result);
    draw_progress(display, 100);
}

static int setup_options(const struct setup_input *input,
                         struct options *options, char *message)
{
    struct options edited;
    const char *error;
    char number_text[5];
    int passes;
    int generic = strcmp(options->mode, "*ALL") == 0;
    int native_disk = strcmp(options->mode, "*PF") == 0;

    edited = *options;
    if (strcmp(edited.mode, "*CPU") == 0 || generic) {
        copy_cl_text(number_text, input->cpu, sizeof(input->cpu));
        edited.cpu_millions = number(number_text, MAX_CPU);
        copy_cl_text(edited.workload, input->workload, sizeof(input->workload));
    }
    if (strcmp(edited.mode, "*CPU") != 0) {
        copy_cl_text(number_text, input->passes, sizeof(input->passes));
        passes = number(number_text, MAX_PASSES);
        copy_cl_text(number_text, input->size, sizeof(input->size));
        if (native_disk) {
            edited.pf_size_mib = number(number_text, MAX_SIZE);
            edited.pf_passes = passes;
        } else {
            edited.size_mib = number(number_text, MAX_SIZE);
            edited.ifs_passes = passes;
            copy_cl_text(edited.directory, input->directory, UI_DIR_LEN);
        }
    }
    if (generic) {
        copy_cl_text(number_text, input->pf_size, sizeof(input->pf_size));
        edited.pf_size_mib = number(number_text, MAX_SIZE);
        copy_cl_text(number_text, input->pf_passes, sizeof(input->pf_passes));
        edited.pf_passes = number(number_text, MAX_PASSES);
    }
    error = validate(&edited);
    if (error != NULL) {
        strcpy(message, error);
        return -1;
    }
    *options = edited;
    return 0;
}

static void draw_group(struct display *display, int row, const char *heading)
{
    display->indicators[GROUP_ROW_INDICATOR + row] = '1';
    field(display->panel.rows[row], SCREEN_WIDTH, heading);
}

static void show_run(struct display *display, const struct options *options,
                     const char *system, struct benchmark_results *results)
{
    struct progress progress;
    char *message = results->message;
    char heading[32];
    enum stage stage;
    unsigned int stages = selected_stages(options);
    enum result_group group = GROUP_NONE;
    enum result_group next_group;
    int row = 0;
    int result;
    size_t length;

    progress.update = display_update;
    progress.finish = display_finish;
    progress.context = display;
    progress.results = results;
    memset(results, 0, sizeof(*results));
    memset(&display->panel, ' ', sizeof(display->panel));
    memcpy(display->panel.system, system, SYSTEM_LEN);
    memset(display->indicators, '0', sizeof(display->indicators));
    display->indicators[INVITE_INDICATOR] = '1';
    display->cancelled = 0;
    display->completed = 0;
    display->last_percent = 0;
    table_row(display->panel.columns,
              "    Workload", "Status", "Rate", "Elapsed s", "Check");
    display->active = STAGE_COUNT;
    for (stage = STAGE_INTEGER; stage < STAGE_COUNT; ++stage) {
        if (stages & (1U << stage)) {
            if (display->active == STAGE_COUNT)
                display->active = stage;
            next_group = stage_groups[stage];
            if (group != next_group) {
                if (next_group == GROUP_CPU) {
                    sprintf(heading, "CPU [%dM]", options->cpu_millions);
                } else {
                    if (group == GROUP_CPU)
                        ++row;
                    if (group == GROUP_NONE || group == GROUP_CPU)
                        draw_group(display, row++, "Disk");
                    if (next_group == GROUP_IFS)
                        sprintf(heading, "  IFS [%d MiB x %d]", options->size_mib,
                                options->ifs_passes);
                    else
                        sprintf(heading, "  PF [%d MiB x %d]", options->pf_size_mib,
                                options->pf_passes);
                }
                draw_group(display, row++, heading);
                group = next_group;
            }
            display->stage_rows[stage] = row++;
            draw_stage(display, stage, "  ", "Queued", NULL);
        }
    }

    errno = 0;
    _Rformat(display->file, "RUNTEST");
    if (errno != 0) {
        display->failed = 1;
        return;
    }
    /* An earlier display read may have left its notification in the queue. */
    while (take_screen_event())
        ;
    field(display->panel.keys, SCREEN_WIDTH, "F12=Cancel");
    result = run(options, stages, message, &progress);
    results->outcome = result;
    results->active = display->active;
    if (display->failed)
        return;
    poll_run_input(display);
    display->indicators[INVITE_INDICATOR] = '0';
    display->indicators[ACTIVE_ROW_INDICATOR + display->stage_rows[display->active]] = '0';
    if (result == 0) {
        field(display->panel.status, STATUS_WIDTH, "Benchmark complete.");
    } else if (result == BENCH_CANCELLED) {
        for (stage = STAGE_INTEGER; stage < STAGE_COUNT; ++stage) {
            if ((stages & (1U << stage)) && !(display->completed & (1U << stage)))
                draw_stage(display, stage, "  ",
                           stage == display->active ? "Canceled" : "Skipped", NULL);
        }
        field(display->panel.status, STATUS_WIDTH, "Benchmark canceled.");
        report("BENCH400 benchmark canceled.");
    } else {
        report(message);
        draw_stage(display, display->active, "!!", "Failed", NULL);
        length = strlen(message);
        field(display->panel.status, STATUS_WIDTH, message);
        if (length > STATUS_WIDTH)
            field(display->panel.detail, SCREEN_WIDTH, message + STATUS_WIDTH);
        display->indicators[ERROR_INDICATOR] = '1';
    }
    field(display->panel.keys, SCREEN_WIDTH,
          "Enter=Setup   F3=Exit   F10=Print   F12=Back");
    write_run(display);
}

static int print_from_display(struct display *display, struct options *options,
                              const struct benchmark_results *results)
{
    struct print_panel panel;
    _SYSindara saved;
    _RIOFB_T *feedback;
    char choice[SYSINFO_LEN + 1];
    char message[MESSAGE_LEN];
    int confirmed = 0;

    memcpy(saved, display->indicators, sizeof(saved));
    memset(&panel, ' ', sizeof(panel));
    memcpy(panel.system, display->panel.system, sizeof(panel.system));
    field(panel.system_info, sizeof(panel.system_info), options->system_info);
    errno = 0;
    _Rformat(display->file, "PRINTSET");
    if (errno != 0)
        return -1;

    for (;;) {
        memset(display->indicators, '0', sizeof(display->indicators));
        if (_Rwrite(display->file, &panel, sizeof(panel))->num_bytes < 0)
            return -1;
        feedback = _Rreadn(display->file, panel.system_info, sizeof(panel.system_info), __DFT);
        if (display->indicators[F3] == '1')
            return 1;
        if (display->indicators[F12] == '1')
            break;
        if (feedback->num_bytes != sizeof(panel.system_info))
            return -1;
        copy_cl_text(choice, panel.system_info, sizeof(panel.system_info));
        if (strcmp(choice, "*YES") == 0 || strcmp(choice, "*NO") == 0) {
            strcpy(options->system_info, choice);
            confirmed = 1;
            break;
        }
        field(panel.message, sizeof(panel.message), "Enter *YES or *NO.");
    }

    errno = 0;
    _Rformat(display->file, "RUNTEST");
    if (errno != 0)
        return -1;
    memcpy(display->indicators, saved, sizeof(saved));
    if (confirmed) {
        if (strcmp(choice, "*YES") == 0) {
            field(display->panel.print_message, SCREEN_WIDTH,
                  "Collecting system information for the report...");
            write_run(display);
            if (display->failed)
                return -1;
        }
        print_report(options, results, message);
        field(display->panel.print_message, SCREEN_WIDTH, message);
    }
    write_run(display);
    return display->failed ? -1 : 0;
}

static int benchmark_setup(struct display *display, struct options *options,
                           const char *system, const char *benchmark)
{
    struct setup_panel setup;
    struct benchmark_results results;
    _SYSindara saved;
    char value[12];
    char message[MESSAGE_LEN];
    char empty[1];
    _RIOFB_T *feedback;
    int result;
    int generic = strcmp(options->mode, "*ALL") == 0;
    int native_disk = strcmp(options->mode, "*PF") == 0;

    memset(&setup, ' ', sizeof(setup));
    memcpy(setup.system, system, SYSTEM_LEN);
    field(setup.benchmark, sizeof(setup.benchmark),
          generic ? "CPU" : benchmark);
    sprintf(value, "%d", options->cpu_millions);
    field(setup.input.cpu, sizeof(setup.input.cpu), value);
    field(setup.input.workload, sizeof(setup.input.workload), options->workload);
    sprintf(value, "%d", native_disk ? options->pf_size_mib : options->size_mib);
    field(setup.input.size, sizeof(setup.input.size), value);
    sprintf(value, "%d", native_disk ? options->pf_passes : options->ifs_passes);
    field(setup.input.passes, sizeof(setup.input.passes), value);
    field(setup.input.directory, sizeof(setup.input.directory),
          options->directory);
    sprintf(value, "%d", options->pf_size_mib);
    field(setup.input.pf_size, sizeof(setup.input.pf_size), value);
    sprintf(value, "%d", options->pf_passes);
    field(setup.input.pf_passes, sizeof(setup.input.pf_passes), value);

    for (;;) {
        memset(display->indicators, '0', sizeof(display->indicators));
        if (generic)
            display->indicators[GENERIC_SETUP] = '1';
        if (strcmp(options->mode, "*DISK") == 0 || native_disk)
            display->indicators[DISK_ONLY] = '1';
        if (strcmp(options->mode, "*CPU") == 0)
            display->indicators[CPU_ONLY] = '1';
        if (strcmp(options->mode, "*CPU") == 0 || native_disk)
            display->indicators[HIDE_DIRECTORY] = '1';
        errno = 0;
        _Rformat(display->file, "SETUP");
        if (errno != 0 || _Rwrite(display->file, &setup, sizeof(setup))->num_bytes < 0)
            return -1;

        feedback = _Rreadn(display->file, &setup.input, sizeof(setup.input), __DFT);
        if (display->indicators[F3] == '1')
            return 1;
        if (display->indicators[F12] == '1')
            return 0;
        if (feedback->num_bytes != sizeof(setup.input))
            return -1;
        if (setup_options(&setup.input, options, message) != 0) {
            field(setup.message, sizeof(setup.message), message);
            continue;
        }

        memset(setup.message, ' ', sizeof(setup.message));
        show_run(display, options, system, &results);
        for (;;) {
            if (display->failed)
                return -1;
            memcpy(saved, display->indicators, sizeof(saved));
            display->indicators[F10] = '0';
            feedback = _Rreadn(display->file, empty, sizeof(empty), __DFT);
            if (display->indicators[F3] == '1')
                return 1;
            if (display->indicators[F10] != '1') {
                if (feedback->num_bytes < 0 && display->indicators[F12] != '1')
                    return -1;
                break;
            }
            memcpy(display->indicators, saved, sizeof(saved));
            result = print_from_display(display, options, &results);
            if (result != 0)
                return result;
        }
    }
}

static int benchmark_menu(struct options *options, char *message)
{
    static const struct {
        const char *mode;
        const char *title;
    } benchmarks[] = {
        {"*ALL", "Generic benchmark"},
        {"*CPU", "CPU benchmark"},
        {"*DISK", "Disk benchmark (IFS)"},
        {"*PF", "Disk benchmark (PF)"}
    };
    struct display display;
    struct menu_panel menu;
    int selection;
    int result;
    _RIOFB_T *feedback;

    if (system("QSYS/CRTDTAQ DTAQ(QTEMP/B4CANCEL) MAXLEN(80)") != 0) {
        strcpy(message, "BENCH400 could not create QTEMP/B4CANCEL. See DSPJOBLOG.");
        return -1;
    }
    display.file = _Ropen("BENCH400/BENCHDSP", "ar+,indicators=y");
    if (display.file == NULL) {
        system("QSYS/DLTDTAQ DTAQ(QTEMP/B4CANCEL)");
        strcpy(message, "BENCH400 menu requires an interactive 5250 session.");
        return -1;
    }
    _Rindara(display.file, display.indicators);
    display.failed = 0;

    memset(&menu, ' ', sizeof(menu));
    system_name(menu.system);
    menu.choice[0] = '1';

    for (;;) {
        memset(display.indicators, '0', sizeof(display.indicators));
        errno = 0;
        _Rformat(display.file, "MAINMENU");
        if (errno != 0 ||
            _Rwrite(display.file, &menu, sizeof(menu))->num_bytes < 0) {
            display.failed = 1;
            break;
        }
        feedback = _Rreadn(display.file, menu.choice, sizeof(menu.choice), __DFT);
        if (display.indicators[F3] == '1' || display.indicators[F12] == '1')
            break;
        if (feedback->num_bytes != sizeof(menu.choice)) {
            display.failed = 1;
            break;
        }
        selection = menu.choice[0] - '1';
        if (selection < 0 || selection >= sizeof(benchmarks) / sizeof(benchmarks[0])) {
            field(menu.message, sizeof(menu.message), "Choose 1, 2, 3 or 4.");
            continue;
        }
        memset(menu.message, ' ', sizeof(menu.message));
        strcpy(options->mode, benchmarks[selection].mode);
        result = benchmark_setup(&display, options, menu.system, benchmarks[selection].title);
        if (result != 0) {
            display.failed = result < 0;
            break;
        }
    }
    _Rclose(display.file);
    if (system("QSYS/DLTDTAQ DTAQ(QTEMP/B4CANCEL)") != 0) {
        strcpy(message, "BENCH400 could not delete QTEMP/B4CANCEL. See DSPJOBLOG.");
        return -1;
    }
    if (display.failed) {
        strcpy(message, "BENCH400 could not read or write the display.");
        return -1;
    }
    return 0;
}
#else
static int read_options(int argc, char **argv, struct options *options)
{
    if (argc > 8)
        return -1;
    if (argc > 1) {
        if (strlen(argv[1]) > MODE_LEN)
            return -1;
        strcpy(options->mode, argv[1]);
    }
    if (argc > 2)
        options->cpu_millions = number(argv[2], MAX_CPU);
    if (argc > 3)
        options->size_mib = number(argv[3], MAX_SIZE);
    if (argc > 4) {
        if (strlen(argv[4]) > DIR_LEN)
            return -1;
        strcpy(options->directory, argv[4]);
    }
    if (argc > 5) {
        if (strlen(argv[5]) > MODE_LEN)
            return -1;
        strcpy(options->workload, argv[5]);
    }
    if (argc > 6)
        options->pf_size_mib = number(argv[6], MAX_SIZE);
    if (argc > 7)
        options->ifs_passes = number(argv[7], MAX_PASSES);
    return 0;
}
#endif

int main(int argc, char **argv)
{
    struct options options = {
        "*ALL", 0, 0, "*DFT", "*DFT", 0, "*", 0, 0, "*YES"
    };
    char message[MESSAGE_LEN];
    const char *error;

#ifdef __ILEC400__
    if (argc == 1) {
        apply_defaults(&options, defaults_for_system());
        if (benchmark_menu(&options, message) == 0)
            return EXIT_SUCCESS;
    } else
#else
    apply_defaults(&options, &fallback_defaults);
#endif
    if (read_options(argc, argv, &options) < 0) {
        strcpy(message, "Use MODE(*ALL), MODE(*CPU), MODE(*DISK) or MODE(*PF).");
    } else {
#ifdef __ILEC400__
        apply_defaults(&options, defaults_for_system());
#endif
        error = validate(&options);
        if (error != NULL)
            strcpy(message, error);
#ifdef __ILEC400__
        else if (strcmp(options.output, "*PRINT") == 0) {
            if (run_printed(&options, message) == 0)
                return EXIT_SUCCESS;
        }
#endif
        else if (run(&options, selected_stages(&options), message, NULL) == 0)
            return EXIT_SUCCESS;
    }

#ifdef __ILEC400__
    {
        int length = (int)strlen(message);
        int counter = 1;
        int error_code = 0;
        char key[4];

        QMHSNDPM("CPF9898", "QCPFMSG   QSYS      ", message, length,
                 "*ESCAPE   ", "*PGMBDY   ", counter, key, &error_code);
    }
#else
    fprintf(stderr, "%s\n", message);
#endif
    return EXIT_FAILURE;
}
