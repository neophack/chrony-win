#ifndef GOT_CONFIG_H
#define GOT_CONFIG_H

#define WINNT 1

#define FEAT_CMDMON 1
#define FEAT_REFCLOCK 1
#define FEAT_IPV6 1
#define FEAT_DEBUG 1
#define DEBUG 1

/* NTS disabled for now until TLS backend is ready */
/* #define FEAT_NTS 1 */

/* Features NOT available on Windows */
/* PRIVOPS_HELPER not defined */
/* FEAT_PRIVDROP not defined */
/* FEAT_SCFILTER not defined */
/* FEAT_RTC not defined */
/* FEAT_SIGND not defined */
/* FEAT_PPS not defined */
/* FEAT_PHC not defined */

/* Platform defines - none of the Unix platforms */
/* LINUX not defined */
/* MACOSX not defined */
/* NETBSD not defined */
/* FREEBSD not defined */
/* SOLARIS not defined */

/* Capabilities */
#define HAVE_IN_PKTINFO 1
#define HAVE_IN6_PKTINFO 1
/* HAVE_LINUX_TIMESTAMPING not defined */
/* HAVE_CLOCK_GETTIME not defined - we use GetSystemTimePreciseAsFileTime */
/* HAVE_RECVMMSG not defined */
/* HAVE_PTHREAD_SETSCHEDPARAM not defined */
/* HAVE_MLOCKALL not defined */
/* HAVE_GETRANDOM not defined */
/* HAVE_ARC4RANDOM not defined */
/* HAVE_MACOS_SYS_TIMEX not defined */

/* Use pthreads for async DNS (via Windows threads emulation) */
/* USE_PTHREAD_ASYNCDNS not defined - we'll use Windows threads */

/* Hash support */
#define FEAT_SECHASH 1

/* Paths */
#define DEFAULT_CONF_FILE "C:\\chrony\\chrony.conf"
#define DEFAULT_HWCLOCK_FILE ""
#define DEFAULT_PID_FILE "C:\\chrony\\chronyd.pid"
#define DEFAULT_RTC_DEVICE ""
#define DEFAULT_USER ""
#define DEFAULT_CHRONYC_USER ""
#define DEFAULT_COMMAND_SOCKET ""
#define CHRONYVARDIR "C:\\chrony\\var"
#define CHRONY_VERSION "4.8-win"
#define CHRONYD_FEATURES ""
#define CHRONYC_FEATURES ""

/* Mail program - not used on Windows */
#define DEFAULT_MAIL_PROGRAM ""
#define MAIL_PROGRAM ""

/* Misc */
#define HAVE_LONG_TIME_T 1
#define HAVE_STRUCT_TIMEX 0
#define NTP_ERA_SPLIT 1970

#ifndef PATH_MAX
#define PATH_MAX 260
#endif

#endif /* GOT_CONFIG_H */
