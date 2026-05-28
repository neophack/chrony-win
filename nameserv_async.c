/*
  chronyd/chronyc - Programs for keeping computer clocks accurate.

 **********************************************************************
 * Copyright (C) Miroslav Lichvar  2014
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

  Functions to asynchronously convert name to IP address

  */

#include "config.h"
#include "sysincl.h"

#include "nameserv_async.h"
#include "logging.h"
#include "memory.h"
#include "privops.h"
#include "sched.h"
#include "util.h"

#ifdef _WIN32

/* ================================================== */
/* Windows implementation using native threads and TCP loopback socketpair */

struct DNS_Async_Instance {
  const char *name;
  DNS_Status status;
  IPAddr addresses[DNS_MAX_ADDRESSES];
  DNS_NameResolveHandler handler;
  void *arg;

  HANDLE thread;
  int notify_fd_read;
  int notify_fd_write;
};

static CRITICAL_SECTION privops_lock;
static int privops_lock_initialized = 0;

static void
ensure_lock_initialized(void)
{
  if (!privops_lock_initialized) {
    InitializeCriticalSection(&privops_lock);
    privops_lock_initialized = 1;
  }
}

static int
create_socketpair(int *read_fd, int *write_fd)
{
  SOCKET listener, connector, acceptor;
  struct sockaddr_in addr;
  int addrlen = sizeof(addr);

  listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (listener == INVALID_SOCKET) return -1;

  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = 0;

  if (bind(listener, (struct sockaddr *)&addr, sizeof(addr)) < 0 ||
      listen(listener, 1) < 0 ||
      getsockname(listener, (struct sockaddr *)&addr, &addrlen) < 0) {
    closesocket(listener);
    return -1;
  }

  connector = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (connector == INVALID_SOCKET) {
    closesocket(listener);
    return -1;
  }

  if (connect(connector, (struct sockaddr *)&addr, addrlen) < 0) {
    closesocket(connector);
    closesocket(listener);
    return -1;
  }

  acceptor = accept(listener, NULL, NULL);
  closesocket(listener);
  if (acceptor == INVALID_SOCKET) {
    closesocket(connector);
    return -1;
  }

  *read_fd = (int)acceptor;
  *write_fd = (int)connector;
  return 0;
}

/* ================================================== */

static unsigned __stdcall
start_resolving(void *anything)
{
  struct DNS_Async_Instance *inst = (struct DNS_Async_Instance *)anything;

  ensure_lock_initialized();
  EnterCriticalSection(&privops_lock);
  inst->status = PRV_Name2IPAddress(inst->name, inst->addresses, DNS_MAX_ADDRESSES);
  LeaveCriticalSection(&privops_lock);

  send((SOCKET)inst->notify_fd_write, "", 1, 0);
  return 0;
}

/* ================================================== */

static void
end_resolving(int fd, int event, void *anything)
{
  struct DNS_Async_Instance *inst = (struct DNS_Async_Instance *)anything;
  int i;

  (void)fd;
  (void)event;

  WaitForSingleObject(inst->thread, INFINITE);
  CloseHandle(inst->thread);

  SCH_RemoveFileHandler(inst->notify_fd_read);
  closesocket((SOCKET)inst->notify_fd_read);
  closesocket((SOCKET)inst->notify_fd_write);

  for (i = 0; inst->status == DNS_Success && i < DNS_MAX_ADDRESSES &&
              inst->addresses[i].family != IPADDR_UNSPEC; i++)
    ;

  (inst->handler)(inst->status, i, inst->addresses, inst->arg);

  Free(inst);
}

/* ================================================== */

void
DNS_Name2IPAddressAsync(const char *name, DNS_NameResolveHandler handler, void *anything)
{
  struct DNS_Async_Instance *inst;

  inst = MallocNew(struct DNS_Async_Instance);
  inst->name = name;
  inst->handler = handler;
  inst->arg = anything;
  inst->status = DNS_Failure;

  if (create_socketpair(&inst->notify_fd_read, &inst->notify_fd_write) < 0) {
    LOG_FATAL("Could not create socketpair for async DNS");
  }

  inst->thread = (HANDLE)_beginthreadex(NULL, 0, start_resolving, inst, 0, NULL);
  if (inst->thread == 0) {
    LOG_FATAL("_beginthreadex() failed");
  }

  SCH_AddFileHandler(inst->notify_fd_read, SCH_FILE_INPUT, end_resolving, inst);
}

/* ================================================== */

#elif defined(USE_PTHREAD_ASYNCDNS)
#include <pthread.h>

/* ================================================== */

struct DNS_Async_Instance {
  const char *name;
  DNS_Status status;
  IPAddr addresses[DNS_MAX_ADDRESSES];
  DNS_NameResolveHandler handler;
  void *arg;

  pthread_t thread;
  int pipe[2];
};

static pthread_mutex_t privops_lock = PTHREAD_MUTEX_INITIALIZER;

/* ================================================== */

static void *
start_resolving(void *anything)
{
  struct DNS_Async_Instance *inst = (struct DNS_Async_Instance *)anything;

  pthread_mutex_lock(&privops_lock);
  inst->status = PRV_Name2IPAddress(inst->name, inst->addresses, DNS_MAX_ADDRESSES);
  pthread_mutex_unlock(&privops_lock);

  /* Notify the main thread that the result is ready */
  if (write(inst->pipe[1], "", 1) < 0)
    ;

  return NULL;
}

/* ================================================== */

static void
end_resolving(int fd, int event, void *anything)
{
  struct DNS_Async_Instance *inst = (struct DNS_Async_Instance *)anything;
  int i;

  if (pthread_join(inst->thread, NULL)) {
    LOG_FATAL("pthread_join() failed");
  }

  SCH_RemoveFileHandler(inst->pipe[0]);
  close(inst->pipe[0]);
  close(inst->pipe[1]);

  for (i = 0; inst->status == DNS_Success && i < DNS_MAX_ADDRESSES &&
              inst->addresses[i].family != IPADDR_UNSPEC; i++)
    ;

  (inst->handler)(inst->status, i, inst->addresses, inst->arg);

  Free(inst);
}

/* ================================================== */

void
DNS_Name2IPAddressAsync(const char *name, DNS_NameResolveHandler handler, void *anything)
{
  struct DNS_Async_Instance *inst;

  inst = MallocNew(struct DNS_Async_Instance);
  inst->name = name;
  inst->handler = handler;
  inst->arg = anything;
  inst->status = DNS_Failure;

  if (pipe(inst->pipe)) {
    LOG_FATAL("pipe() failed");
  }

  UTI_FdSetCloexec(inst->pipe[0]);
  UTI_FdSetCloexec(inst->pipe[1]);

  if (pthread_create(&inst->thread, NULL, start_resolving, inst)) {
    LOG_FATAL("pthread_create() failed");
  }

  SCH_AddFileHandler(inst->pipe[0], SCH_FILE_INPUT, end_resolving, inst);
}

/* ================================================== */

#else
#error No async DNS implementation available
#endif
