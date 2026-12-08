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

/* CP/M-86 uses a 32 KB deflate window.  USE_DEFLATE64 (defined before this
   file is included) would set WSIZE=65536, whose zcalloc product (16384*4)
   overflows 16-bit unsigned to 0 → calloc(0) → NULL slide buffer → CRC=0.
   Defining WSIZE here prevents the 64KB setting at the WSIZE ifndef guard. */
#define WSIZE  0x8000   /* 32 KB deflate window (standard; also satisfies PKDCL_EXPLODE) */

/* nearmalloc/nearfree MUST use the near (DGROUP) heap because the CRC table
   is declared as "ulg near *" and allocated with nearmalloc.  In Watcom
   large model (-ml), plain malloc() returns a FAR pointer; truncating it to
   near causes the CRC table to be written to a wrong address, producing CRC
   mismatches.  _nmalloc/_nfree explicitly allocate from the near heap. */
#ifdef __WATCOMC__
#  include <malloc.h>
#  define nearmalloc   _nmalloc
#  define nearfree     _nfree
#else
#  ifndef nearmalloc
#    define nearmalloc   malloc
#    define nearfree     free
#  endif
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

/* Watcom sprintf() returns int (length written) -- enable the optimised
   Info() path that uses the return value instead of a subsequent strlen(). */
#define INT_SPRINTF

/* Use a static (compile-time) CRC table instead of a dynamically allocated
   near-heap one.  DYNALLOC_CRCTAB uses nearmalloc which under CP/M-86 large
   model must be _nmalloc (DGROUP heap).  The static variant avoids the near
   heap entirely: "local ulg near crc_table[256]" is a 1 KB DGROUP BSS array,
   freed implicitly at exit.  process.c guards free_crc_table() with the same
   ifdef, so no double-free. */
#undef DYNALLOC_CRCTAB

/* Disable --More-- pagination: the SCREENSIZE macro uses a second (column)
   pointer that is passed as NULL when SCREENLWRAP is not defined, causing a
   NULL-pointer write that corrupts memory at DS:0x0000.  CP/M-86 has no
   paginated console; turning MORE off is both correct and necessary. */
#undef MORE

/* The CP/M-86 CCP folds the entire command tail to uppercase before the
   program sees it, so flag characters arrive as uppercase regardless of
   what the user typed.  CMDLINE_TOLOWERCASE tells unzip.c to apply tolower()
   in the flag switch so -t, -l, -j etc. work (same mechanism as CMS_MVS).
   MAYBE_PLAIN_FAT already implies an uppercase-only 8.3 filesystem, so
   the -L (force-lowercase names) and -C (case-insensitive match) flags
   are also suppressed exactly as they are for CMS_MVS. */
#define CMDLINE_TOLOWERCASE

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
