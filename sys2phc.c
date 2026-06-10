#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <net/if.h>
#include <netdrvr/ptp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/iofunc.h>
#include <sys/iomsg.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#if defined(__QNX__)
#include <sys/procmgr.h>
#include <sys/syspage.h>
#endif

#define KP 0.7
#define KI 0.3
#define QGPTP_FREQ_LIMIT_PPB 250000
#define MAX_FREQ_PPB ((double)QGPTP_FREQ_LIMIT_PPB)
#define DEFAULT_INTERVAL_MS 200
#define DEFAULT_STEP_THRESHOLD_NS 100000000LL
#define DEFAULT_READINGS 5
#define DEFAULT_TEST_DURATION_SEC 10
#define DEFAULT_TEST_MAGNITUDE_PPB 250000
#define EMAC_PHY_ADDR 0x00020000UL
#define EMAC_MAP_SIZE 0x10000UL

#define MAC_TCR 0xB00
#define MAC_STSR 0xB08
#define MAC_STNSR 0xB0C
#define MAC_STSUR 0xB10
#define MAC_STNSUR 0xB14
#define TSINIT_MASK (1u << 2)

/* qgptp external/inc/hw/emac_ioctl.h: adjust ptp clock frequency with ppm */
#ifndef EMAC_PTP_ADJ_FREQ_PPM
#define EMAC_PTP_ADJ_FREQ_PPM 52
#endif

typedef struct {
    double kp;
    double ki;
    double freq_ppb;
    double offset_sum;
    int locked;
} pi_servo_t;

static volatile sig_atomic_t running = 1;

static uint32_t reg_read(volatile uint32_t *base, off_t off)
{
    return base[off / 4];
}

static void reg_write(volatile uint32_t *base, off_t off, uint32_t value)
{
    base[off / 4] = value;
}

static void print_usage(const char *prog)
{
    fprintf(stderr,
            "Usage: %s <iface> [interval_ms] [step_threshold_ns] [--test] [--test-ppb ppb] [--test-seconds sec]\n"
            "  iface              network interface with PHC (e.g. emac0)\n"
            "  interval_ms        sync period in ms               (default: %d)\n"
            "  step_threshold_ns  hard-step threshold in ns       (default: %lld)\n"
            "  --test             run 0 / +%d / -%d ppb fixed-frequency checks\n"
            "  --test-ppb ppb     apply a fixed frequency offset and print measured drift\n"
            "  --test-seconds sec fixed frequency test duration   (default: %d)\n"
            "Examples:\n"
            "  %s emac0 200 50000000\n"
            "  %s emac0 --test\n"
            "  %s emac0 200 --test-ppb 250000 --test-seconds 10\n",
            prog,
            DEFAULT_INTERVAL_MS,
            (long long)DEFAULT_STEP_THRESHOLD_NS,
            DEFAULT_TEST_MAGNITUDE_PPB,
            DEFAULT_TEST_MAGNITUDE_PPB,
            DEFAULT_TEST_DURATION_SEC,
            prog,
            prog,
            prog);
}

static int clamp_int(int value, int min_value, int max_value)
{
    if (value < min_value) {
        return min_value;
    }
    if (value > max_value) {
        return max_value;
    }
    return value;
}

static void sig_handler(int sig)
{
    (void)sig;
    running = 0;
}

static void pi_init(pi_servo_t *servo, double kp, double ki)
{
    memset(servo, 0, sizeof(*servo));
    servo->kp = kp;
    servo->ki = ki;
}

static double pi_update(pi_servo_t *servo, int64_t offset_ns,
                        int64_t step_threshold_ns, int *do_step)
{
    double offset = (double)offset_ns;
    double freq_ppb;

    *do_step = 0;
    if (step_threshold_ns > 0 && llabs(offset_ns) > step_threshold_ns) {
        servo->offset_sum = 0.0;
        servo->freq_ppb = 0.0;
        servo->locked = 0;
        *do_step = 1;
        return 0.0;
    }

    servo->offset_sum += offset * servo->ki;
    freq_ppb = servo->kp * offset + servo->offset_sum;

    if (freq_ppb > MAX_FREQ_PPB) {
        servo->offset_sum -= freq_ppb - MAX_FREQ_PPB;
        freq_ppb = MAX_FREQ_PPB;
    }
    if (freq_ppb < -MAX_FREQ_PPB) {
        servo->offset_sum -= freq_ppb + MAX_FREQ_PPB;
        freq_ppb = -MAX_FREQ_PPB;
    }

    servo->freq_ppb = freq_ppb;
    servo->locked = 1;
    return freq_ppb;
}

static uint64_t ts_to_ns(const struct timespec *ts)
{
    return (uint64_t)ts->tv_sec * 1000000000ULL + (uint64_t)ts->tv_nsec;
}

static int64_t measure_sample_delay_ns(const struct timespec *t1,
                                       const struct timespec *t2,
                                       uint64_t cycles_before,
                                       uint64_t cycles_after)
{
#if defined(__QNX__)
    const uint64_t cycles_per_sec = SYSPAGE_ENTRY(qtime)->cycles_per_sec;

    if (cycles_per_sec != 0U && cycles_after >= cycles_before) {
        return (int64_t)(((cycles_after - cycles_before) * 1000000000ULL) /
                         cycles_per_sec);
    }
#else
    (void)cycles_before;
    (void)cycles_after;
#endif

    return (int64_t)(ts_to_ns(t2) - ts_to_ns(t1));
}

static int init_phc_map(volatile uint32_t **reg_base)
{
    void *vaddr;

#if defined(__QNX__) && defined(PROCMGR_AID_MEM_PHYS)
    procmgr_ability(0, PROCMGR_AID_MEM_PHYS, PROCMGR_AID_EOL);
#endif

    vaddr = mmap_device_memory(NULL,
                               EMAC_MAP_SIZE,
                               PROT_READ | PROT_WRITE | PROT_NOCACHE,
                               0,
                               EMAC_PHY_ADDR);
    if (vaddr == MAP_FAILED) {
        perror("mmap_device_memory");
        return -1;
    }

    *reg_base = (volatile uint32_t *)vaddr;
    return 0;
}

static void deinit_phc_map(volatile uint32_t *reg_base)
{
    if (reg_base != NULL) {
        munmap_device_memory((void *)reg_base, EMAC_MAP_SIZE);
    }
}

static uint64_t read_phc_time_ns(volatile uint32_t *reg_base)
{
    uint32_t nsec1;
    uint32_t sec;
    uint32_t nsec2;

    nsec1 = reg_read(reg_base, MAC_STNSR) & 0x7FFFFFFF;
    sec = reg_read(reg_base, MAC_STSR);
    nsec2 = reg_read(reg_base, MAC_STNSR) & 0x7FFFFFFF;

    if (nsec2 < nsec1) {
        sec = reg_read(reg_base, MAC_STSR);
    }

    return (uint64_t)sec * 1000000000ULL + (uint64_t)nsec2;
}

static int write_phc_time_ns(volatile uint32_t *reg_base, uint64_t ns)
{
    uint32_t sec = (uint32_t)(ns / 1000000000ULL);
    uint32_t nsec = (uint32_t)(ns % 1000000000ULL);
    uint32_t tcr;
    int retries = 100000;

    while ((reg_read(reg_base, MAC_TCR) & TSINIT_MASK) != 0U && --retries > 0) {
    }
    if (retries <= 0) {
        fprintf(stderr, "Timed out waiting for TSINIT to clear\n");
        return -1;
    }

    reg_write(reg_base, MAC_STSUR, sec);
    reg_write(reg_base, MAC_STNSUR, nsec & 0x7FFFFFFF);

    tcr = reg_read(reg_base, MAC_TCR);
    reg_write(reg_base, MAC_TCR, tcr | TSINIT_MASK);

    retries = 100000;
    while ((reg_read(reg_base, MAC_TCR) & TSINIT_MASK) != 0U && --retries > 0) {
    }
    if (retries <= 0) {
        fprintf(stderr, "Timed out waiting for PHC update to finish\n");
        return -1;
    }

    return 0;
}

static int ptp_comp_ioctl(int sock, const char *if_name, const ptp_comp_t *comp)
{
    struct ifdrv ifdrv;
    iov_t siov[3];
    io_devctl_t msg;
    ptp_comp_t local = *comp;

    memset(&ifdrv, 0, sizeof(ifdrv));
    snprintf(ifdrv.ifd_name, sizeof(ifdrv.ifd_name), "%s", if_name);
    ifdrv.ifd_cmd = PTP_SET_COMPENSATION;
    ifdrv.ifd_data = NULL;
    ifdrv.ifd_len = sizeof(local);

    memset(&msg, 0, sizeof(msg));
    msg.i.type = _IO_DEVCTL;
    msg.i.combine_len = sizeof(msg.i);
    msg.i.dcmd = SIOCGDRVSPEC;
    msg.i.nbytes = IOCPARM_LEN((unsigned)SIOCGDRVSPEC);

    SETIOV(&siov[0], &msg, sizeof(msg));
    SETIOV(&siov[1], &ifdrv, sizeof(ifdrv));
    SETIOV(&siov[2], &local, sizeof(local));

    return MsgSendv(sock, siov, 3, siov, 3);
}

static int ptp_adj_freq_ioctl(int sock, const char *if_name, int freq_ppb)
{
#if defined(EMAC_PTP_ADJ_FREQ_PPM)
    struct ifdrv ifdrv;
    iov_t siov[3];
    io_devctl_t msg;
    int local_freq = freq_ppb;

    memset(&ifdrv, 0, sizeof(ifdrv));
    snprintf(ifdrv.ifd_name, sizeof(ifdrv.ifd_name), "%s", if_name);
    ifdrv.ifd_cmd = EMAC_PTP_ADJ_FREQ_PPM;
    ifdrv.ifd_data = NULL;
    ifdrv.ifd_len = sizeof(local_freq);

    memset(&msg, 0, sizeof(msg));
    msg.i.type = _IO_DEVCTL;
    msg.i.combine_len = sizeof(msg.i);
    msg.i.dcmd = SIOCGDRVSPEC;
    msg.i.nbytes = IOCPARM_LEN((unsigned)SIOCGDRVSPEC);

    SETIOV(&siov[0], &msg, sizeof(msg));
    SETIOV(&siov[1], &ifdrv, sizeof(ifdrv));
    SETIOV(&siov[2], &local_freq, sizeof(local_freq));

    return MsgSendv(sock, siov, 3, siov, 3);
#else
    (void)sock;
    (void)if_name;
    (void)freq_ppb;
    errno = ENOTSUP;
    return -1;
#endif
}

static int measure_offset(volatile uint32_t *reg_base, int readings,
                          int64_t *offset_ns, int64_t *delay_ns)
{
    int64_t best_delay = INT64_MAX;
    int64_t best_offset = 0;
    int i;

    for (i = 0; i < readings; ++i) {
        struct timespec t1;
        struct timespec t2;
        int64_t interval;
        int64_t midpoint;
        uint64_t phc_ns;
        uint64_t cycles_before = 0;
        uint64_t cycles_after = 0;

        if (clock_gettime(CLOCK_REALTIME, &t1) != 0) {
            perror("clock_gettime(t1)");
            return -1;
        }

#if defined(__QNX__)
        cycles_before = ClockCycles();
#endif

        phc_ns = read_phc_time_ns(reg_base);

#if defined(__QNX__)
        cycles_after = ClockCycles();
#endif

        if (clock_gettime(CLOCK_REALTIME, &t2) != 0) {
            perror("clock_gettime(t2)");
            return -1;
        }

        interval = measure_sample_delay_ns(&t1, &t2, cycles_before, cycles_after);
        if (interval < best_delay) {
            best_delay = interval;
            midpoint = (int64_t)((ts_to_ns(&t1) + ts_to_ns(&t2)) / 2ULL);
            best_offset = midpoint - (int64_t)phc_ns;
        }
    }

    *offset_ns = best_offset;
    *delay_ns = best_delay;
    return 0;
}

static int set_phc_to_system_time(volatile uint32_t *reg_base)
{
    struct timespec sys_now;
    uint64_t phc_ns;

    if (clock_gettime(CLOCK_REALTIME, &sys_now) != 0) {
        perror("clock_gettime(step)");
        return -1;
    }

    phc_ns = ts_to_ns(&sys_now);
    if (write_phc_time_ns(reg_base, phc_ns) != 0) {
        return -1;
    }

    return 0;
}

static int set_phc_compensation(int sock, const char *if_name, double freq_ppb)
{
    ptp_comp_t comp;
    double abs_freq = freq_ppb >= 0.0 ? freq_ppb : -freq_ppb;

    memset(&comp, 0, sizeof(comp));
    comp.positive = (freq_ppb >= 0.0) ? 1 : 0;
    comp.comp = (uint64_t)llround(abs_freq);

    if (ptp_comp_ioctl(sock, if_name, &comp) == -1) {
        perror("PTP_SET_COMPENSATION");
        return -1;
    }

    return 0;
}

static int set_phc_frequency(int sock, const char *if_name, double freq_ppb)
{
    int freq_cmd_ppb = (int)llround(freq_ppb);
    int ret;
    int saved_errno;

    freq_cmd_ppb = clamp_int(freq_cmd_ppb,
                             -QGPTP_FREQ_LIMIT_PPB,
                             QGPTP_FREQ_LIMIT_PPB);

    ret = ptp_adj_freq_ioctl(sock, if_name, freq_cmd_ppb);
    saved_errno = errno;
    if (ret == 0) {
        // fprintf(stderr,
        //         "sys2phc: adj_freq_ioctl(%d ppb) = %d (errno=%d)\n",
        //         freq_cmd_ppb,
        //         ret,
        //         saved_errno);
        return 0;
    }

    // fprintf(stderr,
    //         "sys2phc: adj_freq_ioctl(%d ppb) = %d (errno=%d)\n",
    //         freq_cmd_ppb,
    //         ret,
    //         saved_errno);

    ret = set_phc_compensation(sock, if_name, freq_ppb);
    saved_errno = errno;
    // fprintf(stderr,
    //         "sys2phc: set_compensation(%.0f ppb) = %d (errno=%d)\n",
    //         freq_ppb,
    //         ret,
    //         saved_errno);
    return ret;
}

static int run_fixed_frequency_test(int sock,
                                    const char *if_name,
                                    volatile uint32_t *reg_base,
                                    int readings,
                                    const struct timespec *sleep_ts,
                                    long test_ppb,
                                    long test_seconds)
{
    struct timespec start_ts;
    double command_ppb = (double)test_ppb;
    int64_t first_offset_ns = 0;
    int64_t last_offset_ns = 0;
    int sample_count = 0;

    if (clock_gettime(CLOCK_MONOTONIC, &start_ts) != 0) {
        perror("clock_gettime(test_start)");
        return -1;
    }

        printf("sys2phc: fixed frequency test start ppb=%ld duration=%lds\n",
            test_ppb,
           test_seconds);

    while (running) {
        struct timespec now_ts;
        int64_t offset_ns = 0;
        int64_t delay_ns = 0;
        uint64_t elapsed_ns;
        double measured_drift_ppm = 0.0;

        if (set_phc_frequency(sock, if_name, command_ppb) != 0) {
            return -1;
        }

        if (measure_offset(reg_base, readings, &offset_ns, &delay_ns) != 0) {
            fprintf(stderr, "measure_offset failed during fixed frequency test, retrying...\n");
        } else {
            if (sample_count == 0) {
                first_offset_ns = offset_ns;
            }
            last_offset_ns = offset_ns;
            ++sample_count;

            if (clock_gettime(CLOCK_MONOTONIC, &now_ts) != 0) {
                perror("clock_gettime(test_now)");
                return -1;
            }

            elapsed_ns = ts_to_ns(&now_ts) - ts_to_ns(&start_ts);
            if (elapsed_ns > 0U) {
                measured_drift_ppm =
                    ((double)(last_offset_ns - first_offset_ns) * 1000000.0) /
                    (double)elapsed_ns;
            }

                 printf("[test %4d] offset=%+" PRId64 "ns  delta=%+" PRId64 "ns  drift=%+.3fppm  delay=%" PRId64 "ns\n",
                   sample_count,
                   offset_ns,
                   last_offset_ns - first_offset_ns,
                   measured_drift_ppm,
                   delay_ns);

            if (elapsed_ns >= (uint64_t)test_seconds * 1000000000ULL) {
                break;
            }
        }

        nanosleep(sleep_ts, NULL);
    }

    if (set_phc_frequency(sock, if_name, 0.0) != 0) {
        fprintf(stderr, "sys2phc: failed to restore PHC frequency to 0 after fixed frequency test\n");
        return -1;
    }

    printf("sys2phc: fixed frequency test done samples=%d final_delta=%+" PRId64 "ns\n",
           sample_count,
           last_offset_ns - first_offset_ns);
    return 0;
}

static int run_frequency_test_sequence(int sock,
                                       const char *if_name,
                                       volatile uint32_t *reg_base,
                                       int readings,
                                       const struct timespec *sleep_ts,
                                       long test_seconds)
{
    static const long commands_ppb[] = {
        0,
        DEFAULT_TEST_MAGNITUDE_PPB,
        -DEFAULT_TEST_MAGNITUDE_PPB,
    };
    size_t i;

    for (i = 0; i < (sizeof(commands_ppb) / sizeof(commands_ppb[0])); ++i) {
        int ret = run_fixed_frequency_test(sock,
                                           if_name,
                                           reg_base,
                                           readings,
                                           sleep_ts,
                                           commands_ppb[i],
                                           test_seconds);
        if (ret != 0) {
            return ret;
        }
    }

    return 0;
}

int main(int argc, char **argv)
{
    const char *if_name;
    long interval_ms = DEFAULT_INTERVAL_MS;
    int64_t step_threshold_ns = DEFAULT_STEP_THRESHOLD_NS;
    const int readings = DEFAULT_READINGS;
    long test_ppb = 0;
    long test_seconds = DEFAULT_TEST_DURATION_SEC;
    int test_mode = 0;
    int test_sequence_mode = 0;
    int sock;
    pi_servo_t servo;
    volatile uint32_t *reg_base = NULL;
    struct timespec sleep_ts;
    uint64_t iteration = 0;
    int positional_arg = 0;

    if (argc < 2) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    if_name = argv[1];

    for (int argi = 2; argi < argc; ++argi) {
        if (strcmp(argv[argi], "--test") == 0) {
            test_mode = 1;
            test_sequence_mode = 1;
            continue;
        }
        if (strcmp(argv[argi], "--test-ppb") == 0) {
            if (argi + 1 >= argc) {
                print_usage(argv[0]);
                return EXIT_FAILURE;
            }
            test_ppb = strtol(argv[++argi], NULL, 0);
            test_mode = 1;
            continue;
        }
        if (strcmp(argv[argi], "--test-seconds") == 0) {
            if (argi + 1 >= argc) {
                print_usage(argv[0]);
                return EXIT_FAILURE;
            }
            test_seconds = strtol(argv[++argi], NULL, 0);
            continue;
        }

        if (positional_arg == 0) {
            interval_ms = strtol(argv[argi], NULL, 0);
        } else if (positional_arg == 1) {
            step_threshold_ns = (int64_t)strtoll(argv[argi], NULL, 0);
        } else {
            print_usage(argv[0]);
            return EXIT_FAILURE;
        }
        ++positional_arg;
    }

    if (interval_ms <= 0) {
        fprintf(stderr, "interval_ms must be > 0\n");
        return EXIT_FAILURE;
    }
    if (test_mode && test_seconds <= 0) {
        fprintf(stderr, "test_seconds must be > 0\n");
        return EXIT_FAILURE;
    }

    signal(SIGINT, sig_handler);
    signal(SIGTERM, sig_handler);

    sock = socket(PF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    if (init_phc_map(&reg_base) != 0) {
        close(sock);
        return EXIT_FAILURE;
    }

    pi_init(&servo, KP, KI);

    sleep_ts.tv_sec = interval_ms / 1000;
    sleep_ts.tv_nsec = (interval_ms % 1000) * 1000000L;

    if (test_mode) {
        int ret;

        if (test_sequence_mode) {
            ret = run_frequency_test_sequence(sock,
                                              if_name,
                                              reg_base,
                                              readings,
                                              &sleep_ts,
                                              test_seconds);
        } else {
            ret = run_fixed_frequency_test(sock,
                                           if_name,
                                           reg_base,
                                           readings,
                                           &sleep_ts,
                                           test_ppb,
                                           test_seconds);
        }
        deinit_phc_map(reg_base);
        close(sock);
        printf("sys2phc: shutting down\n");
        return (ret == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    printf("sys2phc: syncing CLOCK_REALTIME -> %s PHC, interval=%ldms step_thresh=%" PRId64 "ns\n",
           if_name,
           interval_ms,
           step_threshold_ns);

    while (running) {
        int64_t offset_ns = 0;
        int64_t delay_ns = 0;
        int do_step = 0;
        double freq_ppb;

        nanosleep(&sleep_ts, NULL);
        if (!running) {
            break;
        }

        if (measure_offset(reg_base, readings, &offset_ns, &delay_ns) != 0) {
            fprintf(stderr, "measure_offset failed, retrying...\n");
            continue;
        }

        freq_ppb = pi_update(&servo, offset_ns, step_threshold_ns, &do_step);

        if (do_step) {
            if (set_phc_to_system_time(reg_base) == 0) {
                printf("[%6" PRIu64 "] STEP  offset=%+" PRId64 "ns -> hard set PHC\n",
                       iteration,
                       offset_ns);
            }
        } else {
            if (set_phc_frequency(sock, if_name, freq_ppb) == 0 && (iteration % 50U) == 0U) {
                printf("[%6" PRIu64 "] offset=%+" PRId64 "ns  freq=%+.0fppb  delay=%" PRId64 "ns\n",
                       iteration,
                       offset_ns,
                       freq_ppb,
                       delay_ns);
            }
        }

        ++iteration;
    }

    deinit_phc_map(reg_base);
    close(sock);
    printf("sys2phc: shutting down\n");
    return EXIT_SUCCESS;
}