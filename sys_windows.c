/*
  chronyd/chronyc - Programs for keeping computer clocks accurate.

 **********************************************************************
 * Copyright (C) 2024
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

  Driver file for the Windows operating system.

  Uses SetSystemTimeAdjustment() for frequency slewing and
  SetSystemTime() for time stepping. Closely follows the macOS
  legacy driver architecture with offset_register and periodic
  drift removal.

  */

#include "config.h"

#ifdef WINNT

#include "sysincl.h"

#include "sys_windows.h"
#include "conf.h"
#include "local.h"
#include "localp.h"
#include "logging.h"
#include "sched.h"
#include "privops.h"
#include "util.h"

/* ================================================== */
/* FILETIME / Unix epoch conversion */

#define FILETIME_UNIX_EPOCH_OFFSET 116444736000000000ULL
#define FILETIME_TICKS_PER_SEC     10000000ULL

/* ================================================== */
/* Clock state - follows macOS legacy pattern */

static double offset_register;
static struct timespec T0;
static double current_freq;
static double adjustment_requested;

#define DRIFT_REMOVAL_INTERVAL      (4.0)
#define DRIFT_REMOVAL_INTERVAL_MIN  (0.5)
#define DRIFT_REMOVAL_RESTART_RATIO (8.0)
#define ERROR_WEIGHT                (0.5)
#define FREQUENCY_RES               (1.0e-9)

static double drift_removal_interval;
static double current_drift_removal_interval;
static struct timespec Tdrift;

static SCH_TimeoutID drift_removal_id;

/* Default tick adjustment value from the system */
static DWORD default_tick_adjustment;
static DWORD default_tick_increment;
static BOOL  default_tick_disabled;

/* Current adjtime-style offset being slewed */
static double adjtime_offset_remaining;

/* ================================================== */
/* Win32 time functions declared in compat_win32.h */

static void
filetime_to_timespec(const FILETIME *ft, struct timespec *ts)
{
  ULARGE_INTEGER uli;
  uli.LowPart = ft->dwLowDateTime;
  uli.HighPart = ft->dwHighDateTime;

  uint64_t ticks = uli.QuadPart - FILETIME_UNIX_EPOCH_OFFSET;
  ts->tv_sec = (time_t)(ticks / FILETIME_TICKS_PER_SEC);
  ts->tv_nsec = (long)((ticks % FILETIME_TICKS_PER_SEC) * 100);
}

static void
timespec_to_filetime(const struct timespec *ts, FILETIME *ft)
{
  ULARGE_INTEGER uli;
  uli.QuadPart = (uint64_t)ts->tv_sec * FILETIME_TICKS_PER_SEC +
                 (uint64_t)(ts->tv_nsec / 100) +
                 FILETIME_UNIX_EPOCH_OFFSET;
  ft->dwLowDateTime = uli.LowPart;
  ft->dwHighDateTime = uli.HighPart;
}

/* ================================================== */

void
win32_read_raw_time(struct timespec *ts)
{
  FILETIME ft;
  GetSystemTimePreciseAsFileTime(&ft);
  filetime_to_timespec(&ft, ts);
}

int
win32_clock_gettime(clockid_t clk_id, struct timespec *ts)
{
  (void)clk_id;
  win32_read_raw_time(ts);
  return 0;
}

int
win32_gettimeofday(struct timeval *tv, struct timezone *tz)
{
  FILETIME ft;
  ULARGE_INTEGER uli;

  (void)tz;

  GetSystemTimePreciseAsFileTime(&ft);
  uli.LowPart = ft.dwLowDateTime;
  uli.HighPart = ft.dwHighDateTime;

  uint64_t ticks = uli.QuadPart - FILETIME_UNIX_EPOCH_OFFSET;
  tv->tv_sec = (long)(ticks / FILETIME_TICKS_PER_SEC);
  tv->tv_usec = (long)((ticks % FILETIME_TICKS_PER_SEC) / 10);

  return 0;
}

int
win32_settimeofday(const struct timeval *tv, const struct timezone *tz)
{
  FILETIME ft;
  SYSTEMTIME st;
  ULARGE_INTEGER uli;

  (void)tz;

  uli.QuadPart = (uint64_t)tv->tv_sec * FILETIME_TICKS_PER_SEC +
                 (uint64_t)tv->tv_usec * 10 +
                 FILETIME_UNIX_EPOCH_OFFSET;
  ft.dwLowDateTime = uli.LowPart;
  ft.dwHighDateTime = uli.HighPart;

  if (!FileTimeToSystemTime(&ft, &st))
    return -1;

  if (!SetSystemTime(&st))
    return -1;

  return 0;
}

int
win32_adjtime(const struct timeval *delta, struct timeval *olddelta)
{
  if (olddelta) {
    double remain = adjtime_offset_remaining;
    olddelta->tv_sec = (long)remain;
    olddelta->tv_usec = (long)((remain - (double)olddelta->tv_sec) * 1.0e6);
  }

  if (delta) {
    double req = (double)delta->tv_sec + (double)delta->tv_usec * 1.0e-6;
    adjtime_offset_remaining = req;

    if (fabs(req) < 1.0e-9) {
      /* Zero adjustment - restore default tick */
      SetSystemTimeAdjustment(default_tick_adjustment, default_tick_disabled);
    } else {
      /* Slew the clock by adjusting the tick rate.
         We target completing the adjustment over ~1 second intervals.
         The adjustment per tick = offset / (ticks_per_second).
         One tick is default_tick_increment (in 100ns units).
         Ticks per second = 10000000 / default_tick_increment.

         We want to add 'req' seconds over a reasonable period.
         Strategy: adjust tick by a fraction to slew at ~500ppm max rate. */
      double slew_rate = req > 0 ? 0.0005 : -0.0005;
      if (fabs(req) < fabs(slew_rate))
        slew_rate = req;

      DWORD new_adj = (DWORD)((double)default_tick_increment * (1.0 + slew_rate));
      if (new_adj == 0) new_adj = 1;
      SetSystemTimeAdjustment(new_adj, FALSE);
    }
  }

  return 0;
}

/* ================================================== */
/* Clock driver functions - same structure as macOS legacy */

static void
clock_initialise(void)
{
  struct timeval newadj, oldadj;

  offset_register = 0.0;
  adjustment_requested = 0.0;
  current_freq = 0.0;
  adjtime_offset_remaining = 0.0;
  drift_removal_interval = DRIFT_REMOVAL_INTERVAL;
  current_drift_removal_interval = DRIFT_REMOVAL_INTERVAL;

  /* Get the default system time adjustment */
  GetSystemTimeAdjustment(&default_tick_adjustment, &default_tick_increment, &default_tick_disabled);

  LCL_ReadRawTime(&T0);
  Tdrift = T0;

  newadj.tv_sec = 0;
  newadj.tv_usec = 0;

  if (PRV_AdjustTime(&newadj, &oldadj) < 0) {
    LOG_FATAL("adjtime() failed");
  }
}

static void
clock_finalise(void)
{
  /* Restore default system time adjustment */
  SetSystemTimeAdjustment(default_tick_adjustment, default_tick_disabled);
}

/* ================================================== */

static void
start_adjust(void)
{
  struct timeval newadj, oldadj;
  struct timespec T1;
  double elapsed, accrued_error, predicted_error;
  double adjust_required, drift_removal_elapsed;
  double rounding_error, old_adjust_remaining;

  LCL_ReadRawTime(&T1);

  elapsed = UTI_DiffTimespecsToDouble(&T1, &T0);
  accrued_error = elapsed * current_freq;

  drift_removal_elapsed = UTI_DiffTimespecsToDouble(&T1, &Tdrift);
  drift_removal_elapsed = MIN(MAX(0.0, drift_removal_elapsed), current_drift_removal_interval);

  predicted_error = (current_drift_removal_interval - drift_removal_elapsed) / 2.0 * current_freq;

  adjust_required = -(accrued_error + offset_register + predicted_error);

  UTI_DoubleToTimeval(adjust_required, &newadj);
  adjustment_requested = UTI_TimevalToDouble(&newadj);
  rounding_error = adjust_required - adjustment_requested;

  if (PRV_AdjustTime(&newadj, &oldadj) < 0) {
    LOG_FATAL("adjtime() failed");
  }

  old_adjust_remaining = UTI_TimevalToDouble(&oldadj);
  offset_register = rounding_error - old_adjust_remaining - predicted_error;
  T0 = T1;
}

/* ================================================== */

static void
stop_adjust(void)
{
  struct timespec T1;
  struct timeval zeroadj, remadj;
  double adjustment_remaining, adjustment_achieved;
  double elapsed, elapsed_plus_adjust;

  zeroadj.tv_sec = 0;
  zeroadj.tv_usec = 0;

  if (PRV_AdjustTime(&zeroadj, &remadj) < 0) {
    LOG_FATAL("adjtime() failed");
  }

  LCL_ReadRawTime(&T1);

  elapsed = UTI_DiffTimespecsToDouble(&T1, &T0);
  adjustment_remaining = UTI_TimevalToDouble(&remadj);

  adjustment_achieved = adjustment_requested - adjustment_remaining;
  elapsed_plus_adjust = elapsed - adjustment_achieved;

  offset_register += current_freq * elapsed_plus_adjust - adjustment_remaining;
  adjustment_requested = 0.0;
  T0 = T1;
}

/* ================================================== */

static void
accrue_offset(double offset, double corr_rate)
{
  (void)corr_rate;
  stop_adjust();
  offset_register += offset;
  start_adjust();
}

/* ================================================== */

static int
apply_step_offset(double offset)
{
  struct timespec old_time, new_time, T1;
  struct timeval new_time_tv;

  stop_adjust();

  LCL_ReadRawTime(&old_time);
  UTI_AddDoubleToTimespec(&old_time, -offset, &new_time);
  UTI_TimespecToTimeval(&new_time, &new_time_tv);

  if (PRV_SetTime(&new_time_tv, NULL) < 0) {
    DEBUG_LOG("settimeofday() failed");
    return 0;
  }

  UTI_AddDoubleToTimespec(&T0, -offset, &T1);
  T0 = T1;

  start_adjust();
  return 1;
}

/* ================================================== */

static double
set_frequency(double new_freq_ppm)
{
  stop_adjust();
  current_freq = new_freq_ppm * 1.0e-6;
  start_adjust();
  return current_freq * 1.0e6;
}

/* ================================================== */

static double
read_frequency(void)
{
  return current_freq * 1.0e6;
}

/* ================================================== */

static void
get_offset_correction(struct timespec *raw, double *corr, double *err)
{
  (void)raw;
  stop_adjust();
  *corr = -offset_register;
  start_adjust();
  if (err)
    *err = 0.0;
}

/* ================================================== */

static void drift_removal_timeout(SCH_ArbitraryArgument not_used);

static void
set_sync_status(int synchronised, double est_error, double max_error)
{
  double interval;

  if (!synchronised) {
    drift_removal_interval = MAX(drift_removal_interval, DRIFT_REMOVAL_INTERVAL);
  } else {
    interval = ERROR_WEIGHT * est_error / (fabs(current_freq) + FREQUENCY_RES);
    drift_removal_interval = MAX(interval, DRIFT_REMOVAL_INTERVAL_MIN);
  }

  if (current_drift_removal_interval / drift_removal_interval > DRIFT_REMOVAL_RESTART_RATIO) {
    SCH_ArbitraryArgument unused = NULL;
    SCH_RemoveTimeout(drift_removal_id);
    drift_removal_timeout(unused);
  }
}

/* ================================================== */

static void
drift_removal_timeout(SCH_ArbitraryArgument not_used)
{
  (void)not_used;
  stop_adjust();
  LCL_ReadRawTime(&Tdrift);
  current_drift_removal_interval = drift_removal_interval;
  start_adjust();
  drift_removal_id = SCH_AddTimeoutByDelay(drift_removal_interval, drift_removal_timeout, NULL);
}

/* ================================================== */

void
SYS_Windows_Initialise(void)
{
  clock_initialise();

  lcl_RegisterSystemDrivers(read_frequency, set_frequency,
                            accrue_offset, apply_step_offset,
                            get_offset_correction,
                            NULL,
                            set_sync_status);

  drift_removal_id = SCH_AddTimeoutByDelay(drift_removal_interval, drift_removal_timeout, NULL);
}

/* ================================================== */

void
SYS_Windows_Finalise(void)
{
  SCH_RemoveTimeout(drift_removal_id);
  clock_finalise();
}

/* ================================================== */

void
SYS_Windows_SetScheduler(int priority)
{
  if (priority) {
    if (!SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS))
      LOG(LOGS_WARN, "Cannot set high priority: error %lu", GetLastError());
  }
}

/* ================================================== */

void
SYS_Windows_MemLockAll(void)
{
  SIZE_T min_ws, max_ws;
  if (GetProcessWorkingSetSize(GetCurrentProcess(), &min_ws, &max_ws)) {
    min_ws += 4 * 1024 * 1024;
    max_ws += 4 * 1024 * 1024;
    SetProcessWorkingSetSize(GetCurrentProcess(), min_ws, max_ws);
  }
}

/* ================================================== */

#endif /* WINNT */
