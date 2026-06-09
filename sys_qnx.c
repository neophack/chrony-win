/*
  chronyd/chronyc - Programs for keeping computer clocks accurate.

  QNX Neutrino system driver.
  Uses QNX-specific ClockAdjust() for frequency control
  and settimeofday() for stepping.
  */

#include "config.h"

#include "sysincl.h"

#include "sys_qnx.h"

#include "conf.h"
#include "local.h"
#include "localp.h"
#include "logging.h"
#include "privops.h"
#include "sched.h"
#include "sys_generic.h"
#include "util.h"

/* ================================================== */

/* Maximum frequency offset accepted by the driver (in ppm) */
#define MAX_FREQ_ADJ 500.0

/* Maximum expected delay in the actual frequency change */
#define MAX_FREQ_ADJ_DELAY 4.0

/* No fast slew on QNX - use generic slew only */
#define MAX_FASTSLEW_RATE 0.0
#define MIN_FASTSLEW_OFFSET 0.0

/* Default system tick rate for QNX (1ms = 1000Hz) */
#define QNX_SYSTICK_RATE 1000

/* ================================================== */

/* Current frequency offset in ppm */
static double freq;

/* ================================================== */
/* Convert frequency in ppm to tick adjustment */

static void
freq_to_tick_adjust(double freq_ppm, _Uint32t *tick_count, _Int32t *tick_nsec_inc)
{
  /* 1 tick = 1/QNX_SYSTICK_RATE seconds = 1e9/QNX_SYSTICK_RATE nanoseconds
     Default tick is 1ms = 1,000,000 ns
     To adjust by X ppm, add X ns per tick (since 1ppm of 1e9ns/tick = 1ns)
     Actually: 1 ppm of 1 tick (1,000,000 ns) = 1 ns
     So tick_nsec_inc = freq_ppm directly (in ns per tick) */
  *tick_count = 1;
  *tick_nsec_inc = (_Int32t)(freq_ppm);

  /* Clamp to reasonable range */
  if (*tick_nsec_inc > 500000)
    *tick_nsec_inc = 500000;
  if (*tick_nsec_inc < -500000)
    *tick_nsec_inc = -500000;
}

/* ================================================== */
/* Convert tick adjustment back to ppm */

static double
tick_adjust_to_freq(_Uint32t tick_count, _Int32t tick_nsec_inc)
{
  if (tick_count == 0)
    return 0.0;

  /* tick_nsec_inc is in ns per tick, which equals ppm directly */
  return (double)tick_nsec_inc;
}

/* ================================================== */

static double
read_frequency(void)
{
  struct _clockadjust ca;

  if (ClockAdjust(CLOCK_REALTIME, NULL, &ca) != 0) {
    DEBUG_LOG("ClockAdjust() read failed");
    return freq;
  }

  freq = tick_adjust_to_freq(ca.tick_count, ca.tick_nsec_inc);
  return freq;
}

/* ================================================== */

static double
set_frequency(double freq_ppm)
{
  struct _clockadjust ca;

  freq_to_tick_adjust(freq_ppm, &ca.tick_count, &ca.tick_nsec_inc);

  if (ClockAdjust(CLOCK_REALTIME, &ca, NULL) != 0) {
    LOG(LOGS_ERR, "ClockAdjust() failed");
    return freq;
  }

  freq = freq_ppm;
  return freq;
}

/* ================================================== */

static int
apply_step_offset(double offset)
{
  struct timespec old_time, new_time;
  struct timeval new_time_tv;
  double err;

  LCL_ReadRawTime(&old_time);
  UTI_AddDoubleToTimespec(&old_time, -offset, &new_time);
  UTI_TimespecToTimeval(&new_time, &new_time_tv);

  if (PRV_SetTime(&new_time_tv, NULL) < 0) {
    DEBUG_LOG("settimeofday() failed");
    return 0;
  }

  LCL_ReadRawTime(&old_time);
  err = UTI_DiffTimespecsToDouble(&old_time, &new_time);

  lcl_InvokeDispersionNotifyHandlers(fabs(err));

  return 1;
}

/* ================================================== */

void
SYS_Qnx_Initialise(void)
{
  /* Read current frequency */
  freq = read_frequency();

  SYS_Generic_CompleteFreqDriver(MAX_FREQ_ADJ, MAX_FREQ_ADJ_DELAY,
                                 read_frequency, set_frequency,
                                 apply_step_offset,
                                 MIN_FASTSLEW_OFFSET, MAX_FASTSLEW_RATE,
                                 NULL, NULL,
                                 NULL, NULL);

  LOG(LOGS_INFO, "QNX system driver initialised");
}

/* ================================================== */

void
SYS_Qnx_Finalise(void)
{
  SYS_Generic_Finalise();
}
