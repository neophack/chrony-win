/*
  chronyd/chronyc - Programs for keeping computer clocks accurate.

 **********************************************************************
 * Copyright (C) Richard P. Curnow  1997-2003
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of version 2 of the GNU General Public License as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 **********************************************************************

  =======================================================================

  This file includes most system header files that the software
  requires to better isolate system dependencies.
  */

#ifndef GOT_SYSINCL_H
#define GOT_SYSINCL_H

#ifdef _WIN32

/* Windows headers - must be included before anything else */
#ifndef FD_SETSIZE
#define FD_SETSIZE 1024
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <mswsock.h>
#include <windows.h>
#include <bcrypt.h>
#include <process.h>
#include <io.h>
#include <direct.h>
#include <shlobj.h>

/* Standard C headers available on Windows */
#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <float.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

#ifdef __MINGW32__
#include <sys/time.h>
#endif

/* Windows POSIX compatibility layer */
#include "compat_win32.h"

#elif defined(__QNXNTO__) || defined(__QNX__) || defined(QNX)

/* QNX Neutrino - POSIX-compliant RTOS */
#include <arpa/inet.h>
#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <float.h>
#include <glob.h>
#include <grp.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <netinet/in.h>
#include <pwd.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <sys/neutrino.h>
#include <time.h>
#include <unistd.h>

/* QNX-specific compatibility */
#ifndef SA_RESTART
#define SA_RESTART 0  /* Not supported on QNX, restart syscalls manually */
#endif

/* QNX in_pktinfo uses ipi_addr (BSD-style), not ipi_spec_dst (Linux) */
#define ipi_spec_dst ipi_addr

/* mkdirat() is not available on QNX - emulate with mkdir().
   The caller must have the full path available. */
static inline int qnx_mkdirat(int dir_fd, const char *pathname, mode_t mode) {
  (void)dir_fd;
  return mkdir(pathname, mode);
}
#define mkdirat(dir_fd, pathname, mode) qnx_mkdirat(dir_fd, pathname, mode)

#else /* !_WIN32 && !__QNXNTO__ - Unix/POSIX systems */

#include <arpa/inet.h>
#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <float.h>
#include <glob.h>
#include <grp.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <netinet/in.h>
#include <pwd.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/shm.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#if defined(LINUX) || defined(FREEBSD) || defined(NETBSD) || defined(SOLARIS) || defined(HAVE_MACOS_SYS_TIMEX)
#include <sys/timex.h>
#endif

#ifdef HAVE_GETRANDOM
#include <sys/random.h>
#endif

#endif /* platform */

#endif /* GOT_SYSINCL_H */
