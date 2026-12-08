/*
  Copyright (c) 1990-2026 Info-ZIP.  All rights reserved.

  See the accompanying file LICENSE, version 2000-Apr-09 or later
  (the contents of which are also included in unzip.h) for terms of use.
*/
/*---------------------------------------------------------------------------
    CP/M-86 specific configuration section:
  ---------------------------------------------------------------------------*/

#ifndef __cpm86cfg_h
#define __cpm86cfg_h

/* Watcom defines MSDOS for all -bt=dos targets.  CP/M-86 is not MS-DOS:
   undefine it here so the MSDOS/DOS_OS2/DOS_H68_OS2_W32 chains in
   unzpriv.h and ttyio.h do not activate. */
#ifdef MSDOS
#  undef MSDOS
#endif

#define __16BIT__
/* SMALL_MEM: sets INBUFSIZ=OUTBUFSIZ=2048, LoadFarString uses far strings.
   MED_MEM would set OUTBUFSIZ=0xFF80 (64KB+), exceeding the farheap slab. */
#define SMALL_MEM
#define EXE_EXTENSION  ".CMD"   /* CP/M-86 executable extension              */

/* Allocate the decompression work area (slide/shrink) dynamically to keep
   the Globals struct under the 64KB Watcom 16-bit struct-size limit. */
#define MALLOC_WORK

/* Watcom's clib malloc() is already near in small/medium model */
#ifndef nearmalloc
#  define nearmalloc   malloc
#  define nearfree     free
#endif

/* CP/M-86 uses OEM character set (no ANSI/Unicode conversion needed) */
#define CRTL_CP_IS_OEM

/* 80x24 as a safe default; CP/M-86 has no IOCTL to query actual size */
#define SCREENSIZE(r,c)  (*(r) = 24, *(c) = 80, 0)

/* 8.3 filename truncation always active (no long filename support) */
#define MAYBE_PLAIN_FAT

/* Timestamp restoration via utime() */
#define TIMESTAMP

/* No subdirectory support */
#define NO_MKDIR

/* strnicmp: Watcom exports it as _strnicmp under strict ANSI; alias it. */
#ifdef __WATCOMC__
#  define strnicmp  _strnicmp
#endif

/* zfmalloc/zffree: far-heap allocation for SMALL_MEM string buffers.
   SMALL_MEM only defines these for MSC/TurboC; Watcom needs its own. */
#if defined(__WATCOMC__) && defined(SMALL_MEM)
#  include <malloc.h>
#  define zfmalloc(sz)   _fmalloc((unsigned)(sz))
#  define zffree(p)      _ffree(p)
#endif

/* CP/M-86 BDOS fn 1 provides non-echo character input (getch equivalent).
   We provide a getch() function in cpm86.c; mark it as working so ttyio.h
   uses our version instead of the POSIX read()-based fallback. */
#define echoff(f)        ((void)(f))
#define echon()          ((void)0)
#define HAVE_WORKING_GETCH

#endif /* !__cpm86cfg_h */
