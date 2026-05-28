#ifndef GOT_COMPAT_WIN32_H
#define GOT_COMPAT_WIN32_H

#ifdef _WIN32

/* ================================================== */
/* Type definitions to replace POSIX types */
/* MinGW provides many of these, MSVC does not */

#ifdef __MINGW32__
#include <sys/types.h>
#endif

#ifndef __MINGW32__
typedef int uid_t;
typedef int gid_t;
#ifndef _PID_T_DEFINED
typedef int pid_t;
#define _PID_T_DEFINED
#endif
typedef int mode_t;
typedef int suseconds_t;
typedef long ssize_t;
#else
/* MinGW provides pid_t, mode_t, ssize_t but NOT uid_t, gid_t, key_t */
typedef int uid_t;
typedef int gid_t;
#endif /* !__MINGW32__ */

#ifndef CLOCK_REALTIME
typedef int clockid_t;
#define CLOCK_REALTIME 0
#endif

/* ================================================== */
/* struct passwd stub */

#ifndef __MINGW32__
struct passwd {
  char *pw_name;
  int pw_uid;
  int pw_gid;
  char *pw_dir;
  char *pw_shell;
};
#else
#include <sys/types.h>
struct passwd {
  char *pw_name;
  uid_t pw_uid;
  gid_t pw_gid;
  char *pw_dir;
  char *pw_shell;
};
#endif

/* ================================================== */
/* struct timezone (not used on Windows but referenced) */

#ifndef _TIMEZONE_DEFINED
#define _TIMEZONE_DEFINED
struct timezone {
  int tz_minuteswest;
  int tz_dsttime;
};
#endif

/* ================================================== */
/* struct iovec replacement */

struct iovec {
  void *iov_base;
  size_t iov_len;
};

/* struct msghdr replacement */
struct msghdr {
  void *msg_name;
  int msg_namelen;
  struct iovec *msg_iov;
  unsigned long msg_iovlen;
  void *msg_control;
  size_t msg_controllen;
  int msg_flags;
};

/* CMSG macros for struct msghdr - always use our own definitions.
   WSA_CMSG_* macros work with WSAMSG struct (different field names),
   so we cannot use them with our POSIX-style struct msghdr.
   wincrypt.h defines CMSG_DATA=1 (unrelated), so undef everything first. */
#undef CMSG_FIRSTHDR
#undef CMSG_NXTHDR
#undef CMSG_DATA
#undef CMSG_SPACE
#undef CMSG_LEN
#undef CMSG_ALIGN

/* Use WSACMSGHDR as cmsghdr type if available */
#ifdef __MINGW32__
typedef WSACMSGHDR cmsghdr_t;
#define CMSG_ALIGN(len) WSA_CMSGHDR_ALIGN(len)
#else
struct cmsghdr {
  size_t cmsg_len;
  int cmsg_level;
  int cmsg_type;
};
typedef struct cmsghdr cmsghdr_t;
#define CMSG_ALIGN(len) (((len) + sizeof(size_t) - 1) & ~(sizeof(size_t) - 1))
#endif

#define CMSG_SPACE(len) (CMSG_ALIGN(sizeof(cmsghdr_t)) + CMSG_ALIGN(len))
#define CMSG_LEN(len)   (CMSG_ALIGN(sizeof(cmsghdr_t)) + (len))
#define CMSG_DATA(cmsg)  ((unsigned char *)(cmsg) + CMSG_ALIGN(sizeof(cmsghdr_t)))
#define CMSG_FIRSTHDR(mhdr) \
  ((mhdr)->msg_controllen >= sizeof(cmsghdr_t) ? \
   (cmsghdr_t *)(mhdr)->msg_control : (cmsghdr_t *)NULL)
#define CMSG_NXTHDR(mhdr, cmsg) \
  (((unsigned char *)(cmsg) + CMSG_ALIGN((cmsg)->cmsg_len) + sizeof(cmsghdr_t) > \
    (unsigned char *)(mhdr)->msg_control + (mhdr)->msg_controllen) ? \
   (cmsghdr_t *)NULL : \
   (cmsghdr_t *)((unsigned char *)(cmsg) + CMSG_ALIGN((cmsg)->cmsg_len)))

/* ================================================== */
/* Socket constants */

#ifndef AF_UNIX
#define AF_UNIX 1
#endif

/* sockaddr_un stub (never actually used on Windows, but keeps code compilable) */
#ifndef __MINGW32__
struct sockaddr_un {
  unsigned short sun_family;
  char sun_path[108];
};
#else
#include <afunix.h>
#endif

#ifndef SHUT_RD
#define SHUT_RD   SD_RECEIVE
#endif
#ifndef SHUT_WR
#define SHUT_WR   SD_SEND
#endif
#ifndef SHUT_RDWR
#define SHUT_RDWR SD_BOTH
#endif

/* Socket options not available on Windows - intentionally NOT defined
   so that #ifdef guards in socket.c properly skip unsupported options:
   SO_BINDTODEVICE, IP_FREEBIND, SO_REUSEPORT, IP_RECVERR, IPV6_RECVERR,
   SO_TIMESTAMP, SCM_TIMESTAMP, SCM_TIMESTAMPNS, SCM_TIMESTAMPING */

#ifndef SCM_RIGHTS
#define SCM_RIGHTS 0x01
#endif

/* Message flags */
#ifndef MSG_ERRQUEUE
#define MSG_ERRQUEUE 0
#endif
#ifndef MSG_TRUNC
#define MSG_TRUNC 0x0100
#endif

/* ================================================== */
/* File descriptor constants */

#ifndef STDIN_FILENO
#define STDIN_FILENO 0
#endif
#ifndef STDOUT_FILENO
#define STDOUT_FILENO 1
#endif
#ifndef STDERR_FILENO
#define STDERR_FILENO 2
#endif

/* ================================================== */
/* Signal constants (stubs for signals that don't exist on Windows) */

#ifndef SIGHUP
#define SIGHUP 0
#endif
#ifndef SIGPIPE
#define SIGPIPE 0
#endif
#ifndef SIGQUIT
#define SIGQUIT 0
#endif
#ifndef SIGUSR1
#define SIGUSR1 0
#endif
#ifndef SIGUSR2
#define SIGUSR2 0
#endif

/* ================================================== */
/* Syslog priority constants (for logging.c compatibility) */

#ifndef LOG_DAEMON
#define LOG_DAEMON  0
#define LOG_PID     0x01
#define LOG_CONS    0x02
#define LOG_EMERG   0
#define LOG_ALERT   1
#define LOG_CRIT    2
#define LOG_ERR     3
#define LOG_WARNING 4
#define LOG_NOTICE  5
#define LOG_INFO    6
#define LOG_DEBUG   7
#endif

/* ================================================== */
/* fcntl constants (stubs) */

#ifndef O_NONBLOCK
#define O_NONBLOCK 0x0004
#endif
#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif
#ifndef O_CLOEXEC
#define O_CLOEXEC  0
#endif

#ifndef F_GETFD
#define F_GETFD 1
#endif
#ifndef F_SETFD
#define F_SETFD 2
#endif
#ifndef F_GETFL
#define F_GETFL 3
#endif
#ifndef F_SETFL
#define F_SETFL 4
#endif
#ifndef FD_CLOEXEC
#define FD_CLOEXEC 1
#endif

/* ================================================== */
/* File permission bits (stubs for Windows) */

#ifndef S_IRUSR
#define S_IRUSR _S_IREAD
#endif
#ifndef S_IWUSR
#define S_IWUSR _S_IWRITE
#endif
#ifndef S_IXUSR
#define S_IXUSR 0
#endif
#ifndef S_IRGRP
#define S_IRGRP 0
#endif
#ifndef S_IWGRP
#define S_IWGRP 0
#endif
#ifndef S_IXGRP
#define S_IXGRP 0
#endif
#ifndef S_IROTH
#define S_IROTH 0
#endif
#ifndef S_IWOTH
#define S_IWOTH 0
#endif
#ifndef S_IXOTH
#define S_IXOTH 0
#endif
#ifndef S_IRWXU
#define S_IRWXU (S_IRUSR | S_IWUSR | S_IXUSR)
#endif
#ifndef S_IRWXG
#define S_IRWXG (S_IRGRP | S_IWGRP | S_IXGRP)
#endif
#ifndef S_IRWXO
#define S_IRWXO (S_IROTH | S_IWOTH | S_IXOTH)
#endif

#ifndef S_ISDIR
#define S_ISDIR(m) (((m) & _S_IFMT) == _S_IFDIR)
#endif
#ifndef S_ISREG
#define S_ISREG(m) (((m) & _S_IFMT) == _S_IFREG)
#endif

/* ================================================== */
/* Function replacements - only define if not already provided */

#ifndef __MINGW32__
#define getpid()    _getpid()
#define getppid()   0

static inline unsigned int sleep(unsigned int seconds) { Sleep(seconds * 1000); return 0; }
static inline int usleep(unsigned int usec) { Sleep(usec / 1000); return 0; }
static inline int chdir(const char *path) { return _chdir(path); }
#define access(path, mode) _access(path, mode)
#define unlink(path) _unlink(path)
#define rmdir(path) _rmdir(path)
#else
/* MinGW provides getpid, sleep, chdir, access, unlink etc. */
#endif

/* These functions are never available on any Windows toolchain */
static inline uid_t getuid(void) { return 0; }
static inline uid_t geteuid(void) { return 0; }
static inline gid_t getgid(void) { return 0; }
static inline gid_t getegid(void) { return 0; }
static inline int setuid(uid_t uid) { (void)uid; return 0; }
static inline int setgid(gid_t gid) { (void)gid; return 0; }
static inline int setsid(void) { return 0; }
static inline int chown(const char *path, uid_t owner, gid_t group) { (void)path; (void)owner; (void)group; return 0; }
static inline int fchown(int fd, uid_t owner, gid_t group) { (void)fd; (void)owner; (void)group; return 0; }
static inline int lchown(const char *path, uid_t owner, gid_t group) { (void)path; (void)owner; (void)group; return 0; }
static inline pid_t fork(void) { return -1; }
static inline int chroot(const char *path) { (void)path; return -1; }
static inline int setgroups(int size, const gid_t *list) { (void)size; (void)list; return 0; }

#ifndef __MINGW32__
static inline int mkdir_compat(const char *path, mode_t mode) { (void)mode; return _mkdir(path); }
#define mkdir(path, mode) mkdir_compat(path, mode)
#else
#define mkdir(path, mode) mkdir(path)
#endif

#ifndef R_OK
#define R_OK 4
#endif
#ifndef W_OK
#define W_OK 2
#endif
#ifndef X_OK
#define X_OK 0
#endif
#ifndef F_OK
#define F_OK 0
#endif

static inline struct passwd *getpwnam(const char *name) {
  static struct passwd pw = { (char*)"", 0, 0, (char*)"", (char*)"" };
  (void)name;
  return &pw;
}

static inline int fcntl(int fd, int cmd, ...) {
  (void)fd; (void)cmd;
  return 0;
}

/* ================================================== */
/* timeval/timespec manipulation - settimeofday / adjtime stubs */

int win32_settimeofday(const struct timeval *tv, const struct timezone *tz);
int win32_adjtime(const struct timeval *delta, struct timeval *olddelta);
int win32_gettimeofday(struct timeval *tv, struct timezone *tz);
void win32_read_raw_time(struct timespec *ts);
int win32_clock_gettime(clockid_t clk_id, struct timespec *ts);

#define settimeofday win32_settimeofday
#define adjtime win32_adjtime
#ifndef __MINGW32__
#define gettimeofday win32_gettimeofday
#endif
#define clock_gettime win32_clock_gettime

/* Dev null */
#define DEV_NULL "NUL"

/* Windows struct in_pktinfo uses ipi_addr, not ipi_spec_dst */
#define ipi_spec_dst ipi_addr

/* random/srandom - map to rand/srand */
#ifndef srandom
static inline void srandom(unsigned int seed) { srand(seed); }
#endif
#ifndef random
static inline long random(void) { return (long)rand(); }
#endif

/* ================================================== */
/* Winsock compatibility */

/* Socket error mapping - only for MSVC (MinGW already maps these) */
#ifndef __MINGW32__
#define EAFNOSUPPORT    WSAEAFNOSUPPORT
#define ECONNREFUSED    WSAECONNREFUSED
#define ECONNRESET      WSAECONNRESET
#define EHOSTUNREACH    WSAEHOSTUNREACH
#define ENETUNREACH     WSAENETUNREACH
#define ENOTCONN        WSAENOTCONN
#define ETIMEDOUT       WSAETIMEDOUT
#define EADDRINUSE      WSAEADDRINUSE
#define EADDRNOTAVAIL   WSAEADDRNOTAVAIL
#define EALREADY        WSAEALREADY
#define ECONNABORTED    WSAECONNABORTED
#define EINPROGRESS     WSAEINPROGRESS
#define EMSGSIZE        WSAEMSGSIZE
#define ENETRESET       WSAENETRESET
#define ENOBUFS         WSAENOBUFS
#define ENOPROTOOPT     WSAENOPROTOOPT
#define ENOTSOCK        WSAENOTSOCK
#define EOPNOTSUPP      WSAEOPNOTSUPP
#define EWOULDBLOCK     WSAEWOULDBLOCK
#endif

/* ================================================== */
/* ioctl replacement for non-socket use */

#ifndef __MINGW32__
static inline int ioctl(int fd, unsigned long request, ...) {
  (void)fd; (void)request;
  return -1;
}
#endif

/* ================================================== */
/* Shared memory compatibility stubs */

#ifndef IPC_PRIVATE
#define IPC_PRIVATE 0
#define IPC_CREAT   0x0200
#define IPC_EXCL    0x0400
#define IPC_RMID    0
#endif

#ifndef __MINGW32__
typedef int key_t;
#else
/* MinGW does not provide key_t either */
typedef int key_t;
#endif

static inline int shmget(key_t key, size_t size, int shmflg) { (void)key; (void)size; (void)shmflg; return -1; }
static inline void *shmat(int shmid, const void *shmaddr, int shmflg) { (void)shmid; (void)shmaddr; (void)shmflg; return (void *)(intptr_t)-1; }
static inline int shmdt(const void *shmaddr) { (void)shmaddr; return -1; }

/* ================================================== */
/* Syslog stubs */

static inline void openlog(const char *ident, int option, int facility) { (void)ident; (void)option; (void)facility; }
static inline void closelog(void) {}

#endif /* _WIN32 */

#endif /* GOT_COMPAT_WIN32_H */
