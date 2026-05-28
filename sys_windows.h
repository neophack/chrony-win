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

  */

#ifndef GOT_SYS_WINDOWS_H
#define GOT_SYS_WINDOWS_H

extern void SYS_Windows_Initialise(void);
extern void SYS_Windows_Finalise(void);
extern void SYS_Windows_SetScheduler(int priority);
extern void SYS_Windows_MemLockAll(void);

#endif /* GOT_SYS_WINDOWS_H */
