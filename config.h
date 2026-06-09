#ifndef GOT_CONFIG_H
#define GOT_CONFIG_H

/* ============================================================================
   Platform detection and configuration
   ============================================================================ */

#if defined(QNX)
/* ---- QNX Neutrino ---- */
#define FEAT_CMDMON 1
#define FEAT_REFCLOCK 1
#define FEAT_IPV6 1
#define FEAT_DEBUG 1
#define DEBUG 1

#define HAVE_IN_PKTINFO 1
#define HAVE_IN6_PKTINFO 1
#define HAVE_CLOCK_GETTIME 1
#define HAVE_PTHREAD_SETSCHEDPARAM 1
#define USE_PTHREAD_ASYNCDNS 1

/* Features NOT available on QNX */
/* FEAT_NTS not defined */
/* FEAT_PRIVDROP not defined */
/* FEAT_SCFILTER not defined */
/* FEAT_RTC not defined */
/* FEAT_SIGND not defined */
/* FEAT_PPS not defined */
/* FEAT_PHC not defined */
#ifndef HAVE_MLOCKALL
#define HAVE_MLOCKALL 1
#endif
/* HAVE_GETRANDOM not defined */
/* HAVE_ARC4RANDOM not defined */

#define FEAT_SECHASH 1

#define DEFAULT_CONF_FILE "/etc/chrony/chrony.conf"
#define DEFAULT_HWCLOCK_FILE ""
#define DEFAULT_PID_FILE "/var/run/chronyd.pid"
#define DEFAULT_RTC_DEVICE ""
#define DEFAULT_USER ""
#define DEFAULT_CHRONYC_USER ""
#define DEFAULT_COMMAND_SOCKET "/var/run/chrony/chronyd.sock"
#define CHRONYVARDIR "/var/lib/chrony"
#define CHRONY_VERSION "4.8-qnx"
#define CHRONYD_FEATURES ""
#define CHRONYC_FEATURES ""

#define HAVE_LONG_TIME_T 1
#define NTP_ERA_SPLIT 1970

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#elif defined(WINNT) || defined(_WIN32)
/* ---- Windows ---- */
#define WINNT 1

#define FEAT_CMDMON 1
#define FEAT_REFCLOCK 1
#define FEAT_IPV6 1
#define FEAT_DEBUG 1
#define DEBUG 1

#define HAVE_IN_PKTINFO 1
#define HAVE_IN6_PKTINFO 1

/* Features NOT available on Windows */
/* FEAT_NTS not defined */
/* FEAT_PRIVDROP not defined */
/* FEAT_SCFILTER not defined */
/* FEAT_RTC not defined */
/* FEAT_SIGND not defined */
/* FEAT_PPS not defined */
/* FEAT_PHC not defined */
/* HAVE_CLOCK_GETTIME not defined */
/* HAVE_PTHREAD_SETSCHEDPARAM not defined */
/* HAVE_MLOCKALL not defined */
/* HAVE_GETRANDOM not defined */
/* HAVE_ARC4RANDOM not defined */
/* USE_PTHREAD_ASYNCDNS not defined */

#define FEAT_SECHASH 1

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

#define HAVE_LONG_TIME_T 1
#define HAVE_STRUCT_TIMEX 0
#define NTP_ERA_SPLIT 1970

#ifndef PATH_MAX
#define PATH_MAX 260
#endif

#else
/* ---- Generic Unix/Linux ---- */
#define LINUX 1

#define FEAT_CMDMON 1
#define FEAT_REFCLOCK 1
#define FEAT_IPV6 1
#define FEAT_DEBUG 1
#define DEBUG 1

#define HAVE_IN_PKTINFO 1
#define HAVE_IN6_PKTINFO 1
#define HAVE_CLOCK_GETTIME 1
#define HAVE_PTHREAD_SETSCHEDPARAM 1

#define FEAT_SECHASH 1

#define DEFAULT_CONF_FILE "/etc/chrony.conf"
#define DEFAULT_HWCLOCK_FILE ""
#define DEFAULT_PID_FILE "/var/run/chronyd.pid"
#define DEFAULT_RTC_DEVICE ""
#define DEFAULT_USER ""
#define DEFAULT_CHRONYC_USER ""
#define DEFAULT_COMMAND_SOCKET "/var/run/chrony/chronyd.sock"
#define CHRONYVARDIR "/var/lib/chrony"
#define CHRONY_VERSION "4.8"
#define CHRONYD_FEATURES ""
#define CHRONYC_FEATURES ""

#define HAVE_LONG_TIME_T 1
#define NTP_ERA_SPLIT 1970

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#endif /* platform selection */

/* Common settings */
#define DEFAULT_MAIL_PROGRAM ""
#define MAIL_PROGRAM ""

#endif /* GOT_CONFIG_H */
