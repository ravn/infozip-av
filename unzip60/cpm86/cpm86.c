/*
  Copyright (c) 1990-2026 Info-ZIP.  All rights reserved.

  See the accompanying file LICENSE, version 2000-Apr-09 or later
  (the contents of which are also included in unzip.h) for terms of use.
*/
/*---------------------------------------------------------------------------

  cpm86.c

  CP/M-86 platform code for Info-ZIP UnZip 6.0.

  Based on flexos/flexos.c (which is itself based on msdos/msdos.c).

  CP/M-86 is a flat 8086 real-mode OS: no subdirectory support, 8.3
  filenames only.  ZIP paths are always stripped to the basename (implicit
  -j behaviour).  Directory entries are silently skipped.

  Contains:  do_wild()
             mapattr()
             mapname()
             map2fat()
             checkdir()
             close_outfile()
             dateformat()
             version()

  ---------------------------------------------------------------------------*/

#define UNZIP_INTERNAL
#include "unzip.h"

#include <time.h>
#include <utime.h>
#include <sys/stat.h>
#include <dirent.h>
#include "tinycpm.h"    /* _cpm_conin() via #pragma aux (BDOS fn 1) */

static int created_dir;       /* used by mapname(), checkdir() */
static int renamed_fullpath;  /* ditto */

/*---------------------------------------------------------------------------
    Strings used in cpm86.c
  ---------------------------------------------------------------------------*/

#ifndef SFX
static ZCONST char Far CantAllocateWildcard[] =
    "warning:  cannot allocate wildcard buffers\n";
#endif
static ZCONST char Far WarnDirTraversSkip[] =
    "warning:  skipped \"../\" path component(s) in %s\n";
static ZCONST char Far ConversionFailed[] =
    "mapname:  conversion of %s failed\n";
static ZCONST char Far PathTooLongTrunc[] =
    "checkdir warning:  path too long; truncating\n                   %s\n"
    "                -> %s\n";


#ifndef SFX

/************************/
/*  Function do_wild()  */
/************************/

/* Verbatim from flexos/flexos.c -- uses POSIX opendir/readdir which our
   direntcpm.c provides.  The trailing-dot dance (lines with strrchr '.') is
   intentional: CP/M-86 entries from readdir may have or lack the extension
   dot, and the match() wildcard engine expects consistent representation. */

char *do_wild(__G__ wildspec)
    __GDEF
    ZCONST char *wildspec;
{
    static DIR *wild_dir = (DIR *)NULL;
    static ZCONST char *wildname;
    static char *dirname, matchname[FILNAMSIZ];
    static int notfirstcall = FALSE, have_dirname, dirnamelen;
    char *fnamestart;
    struct dirent *file;

    if (!notfirstcall) {
        notfirstcall = TRUE;

        if (!iswild(wildspec)) {
            strncpy(matchname, wildspec, FILNAMSIZ);
            matchname[FILNAMSIZ-1] = '\0';
            have_dirname = FALSE;
            wild_dir = NULL;
            return matchname;
        }

        if ((wildname = strrchr(wildspec, '/')) == (ZCONST char *)NULL &&
            (wildname = strrchr(wildspec, ':')) == (ZCONST char *)NULL) {
            dirname = ".";
            dirnamelen = 1;
            have_dirname = FALSE;
            wildname = wildspec;
        } else {
            ++wildname;
            dirnamelen = (int)(wildname - wildspec);
            if ((dirname = (char *)malloc(dirnamelen+1)) == (char *)NULL) {
                Info(slide, 1, ((char *)slide,
                  LoadFarString(CantAllocateWildcard)));
                strncpy(matchname, wildspec, FILNAMSIZ);
                matchname[FILNAMSIZ-1] = '\0';
                return matchname;
            }
            strncpy(dirname, wildspec, dirnamelen);
            dirname[dirnamelen] = '\0';
            have_dirname = TRUE;
        }

        if ((wild_dir = opendir(dirname)) != (DIR *)NULL) {
            if (have_dirname) {
                strcpy(matchname, dirname);
                fnamestart = matchname + dirnamelen;
            } else
                fnamestart = matchname;
            while ((file = readdir(wild_dir)) != (struct dirent *)NULL) {
                strcpy(fnamestart, file->d_name);
                if (strrchr(fnamestart, '.') == (char *)NULL)
                    strcat(fnamestart, ".");
                if (match(fnamestart, wildname, 1 WISEP) &&
                    strcmp(fnamestart, ".") && strcmp(fnamestart, "..")) {
                    fnamestart += strlen(fnamestart) - 1;
                    if (*fnamestart == '.') *fnamestart = '\0';
                    return matchname;
                }
            }
            closedir(wild_dir);
            wild_dir = (DIR *)NULL;
        }

        strncpy(matchname, wildspec, FILNAMSIZ);
        matchname[FILNAMSIZ-1] = '\0';
        return matchname;
    }

    if (wild_dir == (DIR *)NULL) {
        notfirstcall = FALSE;
        if (have_dirname) free(dirname);
        return (char *)NULL;
    }

    if (have_dirname) {
        fnamestart = matchname + dirnamelen;
    } else
        fnamestart = matchname;
    while ((file = readdir(wild_dir)) != (struct dirent *)NULL) {
        strcpy(fnamestart, file->d_name);
        if (strrchr(fnamestart, '.') == (char *)NULL)
            strcat(fnamestart, ".");
        if (match(fnamestart, wildname, 1 WISEP)) {
            fnamestart += strlen(fnamestart) - 1;
            if (*fnamestart == '.') *fnamestart = '\0';
            return matchname;
        }
    }

    closedir(wild_dir);
    wild_dir = (DIR *)NULL;
    notfirstcall = FALSE;
    if (have_dirname) free(dirname);
    return (char *)NULL;

} /* end function do_wild() */

#endif /* !SFX */


/**********************/
/* Function mapattr() */
/**********************/

int mapattr(__G)
    __GDEF
{
    /* Copy low 3 attribute bits (R/O, hidden, system) and set archive bit. */
    G.pInfo->file_attr = (unsigned)(G.crec.external_file_attributes & 7) | 32;
    return 0;

} /* end function mapattr() */


/**********************/
/* Function map2fat() */
/**********************/

/* 8.3 truncation -- verbatim from flexos/flexos.c */

static void map2fat(pathcomp, last_dot)
    char *pathcomp, *last_dot;
{
    char *pEnd = pathcomp + strlen(pathcomp);

    if (last_dot == (char *)NULL) {
        char *plu = strrchr(pathcomp, '_');

        if (plu == (char *)NULL) {
            if (pEnd > pathcomp+8)
                *(pEnd = pathcomp+8) = '\0';
        } else if (MIN(plu - pathcomp, 8) + MIN(pEnd - plu - 1, 3) > 8) {
            last_dot = plu;
        } else if ((pEnd - pathcomp) > 8)
            pathcomp[8] = '\0';
    }

    if (last_dot != (char *)NULL) {
        *last_dot = '.';

        if ((last_dot - pathcomp) > 8) {
            char *p = last_dot, *q = pathcomp+8;
            int i;
            for (i = 0; (i < 4) && *p; ++i)
                *q++ = *p++;
            *q = '\0';
        } else if ((pEnd - last_dot) > 4)
            last_dot[4] = '\0';
    }

} /* end function map2fat() */


/**********************/
/* Function mapname() */
/**********************/

int mapname(__G__ renamed)
    __GDEF
    int renamed;
/*
 * CP/M-86 is flat: paths are always stripped to the basename.
 * Directory entries in the archive are silently skipped.
 * "../" traversal is detected and warned about even though we strip paths.
 *
 * returns:
 *  MPN_OK          - no problem detected
 *  MPN_INF_TRUNC   - caution (truncated filename)
 *  MPN_INF_SKIP    - info "skip entry" (directory entry)
 *  MPN_ERR_SKIP    - error -> skip entry
 *  MPN_ERR_TOOLONG - error -> path is too long
 *  MPN_NOMEM       - error (memory allocation failed) -> skip entry
 *  [also MPN_VOL_LABEL]
 */
{
    char pathcomp[FILNAMSIZ];
    char *pp, *cp = (char *)NULL;
    char *lastsemi = (char *)NULL;
    char *last_dot = (char *)NULL;
    int dotname = FALSE;
    int killed_ddot = FALSE;
    int error = MPN_OK;
    register unsigned workch;

    if (G.pInfo->vollabel)
        return MPN_VOL_LABEL;   /* CP/M-86 cannot set disk volume labels */

/*---------------------------------------------------------------------------
    Initialize.
  ---------------------------------------------------------------------------*/

    created_dir = FALSE;
    renamed_fullpath = FALSE;

    if (renamed) {
        cp = G.filename - 1;
        while (*++cp)
            if (*cp == '\\') *cp = '/';
        cp = G.filename;
        if (G.filename[0] == '/') {
            renamed_fullpath = TRUE;
            pathcomp[0] = '/';
            pathcomp[1] = '\0';
            ++cp;
        } else if (isalpha((uch)G.filename[0]) && G.filename[1] == ':') {
            renamed_fullpath = TRUE;
            pp = pathcomp;
            *pp++ = *cp++; *pp++ = *cp++;
            if (*cp == '/') *pp++ = *cp++;
            *pp = '\0';
        }
    }

    if ((error = checkdir(__G__ pathcomp, INIT)) != 0)
        return error;

    *pathcomp = '\0';
    pp = pathcomp;

    if (!renamed) {
        /* Always extract basename only: scan for the last '/'. */
        cp = (char *)strrchr(G.filename, '/');
        if (cp == (char *)NULL) {
            cp = G.filename;
        } else {
            /* Scan stripped prefix for "../" traversal. */
            const char *scan = G.filename;
            while (scan < cp) {
                if (scan[0] == '.' && scan[1] == '.' &&
                    (scan[2] == '/' || scan[2] == '\0')) {
                    killed_ddot = TRUE;
                    break;
                }
                while (*scan && *scan != '/') ++scan;
                if (*scan == '/') ++scan;
            }
            ++cp;   /* skip past the '/' */
        }
    }

    /* Skip directory-only entries (trailing '/') */
    if (G.filename[strlen(G.filename) - 1] == '/') {
        checkdir(__G__ G.filename, GETPATH);
        return (error & ~MPN_MASK) | MPN_INF_SKIP;
    }

    /* Warn about stripped "../" components */
    if (killed_ddot && QCOND2) {
        Info(slide, 0, ((char *)slide, LoadFarString(WarnDirTraversSkip),
          FnFilter1(G.filename)));
        if (!(error & ~MPN_MASK))
            error = (error & MPN_MASK) | PK_WARN;
    }

/*---------------------------------------------------------------------------
    Main character-mapping loop over the basename.
  ---------------------------------------------------------------------------*/

    while ((workch = (uch)*cp++) != 0) {

        switch (workch) {
            case '/':
                /* Should not occur (we took basename), but guard anyway:
                   reset pathcomp and continue as if starting fresh. */
                *pathcomp = '\0';
                pp = pathcomp;
                last_dot = (char *)NULL;
                lastsemi = (char *)NULL;
                dotname = FALSE;
                break;

            case '.':
                if (pp == pathcomp) {
                    if (*cp == '.' && cp[1] == '/') {
                        *pp++ = '.'; ++cp;  /* "../" kept as ".." temporarily */
                    } else {
                        *pp++ = '_';        /* leading dot: .exrc -> _.exrc */
                        dotname = TRUE;
                    }
                } else if (dotname) {
                    /* Second dot after leading dot: shift to remove extra '_' */
                    dotname = FALSE;
                    *pp = '\0';
                    pp = pathcomp + 1;
                    while (pp[1]) { *pp = pp[1]; ++pp; }
                }
                last_dot = pp;
                *pp++ = '_';    /* convert dot to underscore; map2fat restores */
                break;

            /* Characters illegal on FAT / CP/M-86 filesystems */
            case '[': case ']': case '+': case ',': case '=':
            case ':': case '\\': case '"': case '<': case '>':
            case '|': case '*': case '?':
                *pp++ = '_';
                break;

            case ';':           /* start of VMS version suffix? */
                lastsemi = pp;
                break;

            case ' ':
                if (uO.sflag) *pp++ = '_';
                else *pp++ = (char)workch;
                break;

            default:
                if (isprint(workch) || workch >= 127)
                    *pp++ = (char)workch;
        }

    } /* end while */

    *pp = '\0';

    /* Strip VMS version numbers (";###") */
    if (!uO.V_flag && lastsemi) {
        pp = lastsemi;
        while (isdigit((uch)(*pp))) ++pp;
        if (*pp == '\0') *lastsemi = '\0';
    }

    map2fat(pathcomp, last_dot);    /* 8.3 truncation in place */

    if (*pathcomp == '\0') {
        Info(slide, 1, ((char *)slide, LoadFarString(ConversionFailed),
          FnFilter1(G.filename)));
        return (error & ~MPN_MASK) | MPN_ERR_SKIP;
    }

    checkdir(__G__ pathcomp, APPEND_NAME);
    checkdir(__G__ G.filename, GETPATH);

    return error;

} /* end function mapname() */


/***********************/
/* Function checkdir() */
/***********************/

int checkdir(__G__ pathcomp, flag)
    __GDEF
    char *pathcomp;
    int flag;
/*
 * Minimal implementation: CP/M-86 is flat, so we only manage a path buffer.
 * No directory creation, no stat() calls.
 *
 * returns:
 *  MPN_OK        - no problem
 *  MPN_INF_TRUNC - (APPEND_NAME) filename was truncated
 *  MPN_NOMEM     - malloc failed
 *  MPN_INVALID   - called with unknown flag (should not happen)
 */
{
    static int   rootlen  = 0;
    static char *rootpath = (char *)NULL;
    static char *buildpath;
    static char *end;

#   define FN_MASK  7
#   define FUNCTION (flag & FN_MASK)

/*---------------------------------------------------------------------------
    INIT: allocate buffer for the filename being extracted.
  ---------------------------------------------------------------------------*/

    if (FUNCTION == INIT) {
        if ((buildpath = (char *)malloc(strlen(G.filename) + rootlen + 3))
            == (char *)NULL)
            return MPN_NOMEM;
        if (renamed_fullpath) {
            end = buildpath;
            while ((*end = *pathcomp++) != '\0') ++end;
        } else if (rootlen > 0) {
            strcpy(buildpath, rootpath);
            end = buildpath + rootlen;
        } else {
            *buildpath = '\0';
            end = buildpath;
        }
        return MPN_OK;
    }

/*---------------------------------------------------------------------------
    APPEND_DIR: CP/M-86 is flat -- silently discard directory components.
  ---------------------------------------------------------------------------*/

    if (FUNCTION == APPEND_DIR) {
        return MPN_OK;
    }

/*---------------------------------------------------------------------------
    APPEND_NAME: append the filename to the path buffer.
  ---------------------------------------------------------------------------*/

    if (FUNCTION == APPEND_NAME) {
        while ((*end = *pathcomp++) != '\0') {
            ++end;
            if ((end - buildpath) >= FILNAMSIZ) {
                *--end = '\0';
                Info(slide, 1, ((char *)slide, LoadFarString(PathTooLongTrunc),
                  FnFilter1(G.filename), FnFilter2(buildpath)));
                return MPN_INF_TRUNC;
            }
        }
        return MPN_OK;
    }

/*---------------------------------------------------------------------------
    GETPATH: return the assembled path and free the buffer.
  ---------------------------------------------------------------------------*/

    if (FUNCTION == GETPATH) {
        strcpy(pathcomp, buildpath);
        free(buildpath);
        buildpath = end = (char *)NULL;
        return MPN_OK;
    }

/*---------------------------------------------------------------------------
    ROOT: store an extraction-target drive prefix (e.g. "B:").
    Only the drive letter and colon are meaningful on CP/M-86; there are
    no subdirectories to create.
  ---------------------------------------------------------------------------*/

#if (!defined(SFX) || defined(SFX_EXDIR))
    if (FUNCTION == ROOT) {
        if (pathcomp == (char *)NULL) { rootlen = 0; return MPN_OK; }
        if (rootlen > 0) return MPN_OK;
        if ((rootlen = strlen(pathcomp)) > 0) {
            if ((rootpath = (char *)malloc(rootlen + 2)) == (char *)NULL) {
                rootlen = 0; return MPN_NOMEM;
            }
            strcpy(rootpath, pathcomp);
            /* Ensure path ends with '/' for later strcat */
            if (rootpath[rootlen-1] != '/' && rootpath[rootlen-1] != ':') {
                rootpath[rootlen++] = '/';
                rootpath[rootlen]   = '\0';
            }
        }
        return MPN_OK;
    }
#endif /* !SFX || SFX_EXDIR */

/*---------------------------------------------------------------------------
    END: free rootpath before program exit.
  ---------------------------------------------------------------------------*/

    if (FUNCTION == END) {
        if (rootlen > 0) {
            free(rootpath);
            rootpath = (char *)NULL;
            rootlen  = 0;
        }
        return MPN_OK;
    }

    return MPN_INVALID;

} /* end function checkdir() */


/****************************/
/* Function close_outfile() */
/****************************/

int close_outfile(__G)
    __GDEF
/*
 * CP/M-86 VERSION
 *
 * Close the output file, restore its timestamp from the ZIP directory
 * record, and set read-only attribute if the archive entry requests it.
 */
{
    struct utimbuf ub;
    struct tm t;

    if (fclose(G.outfile) == EOF)
        return PK_WARN;

    /* Restore timestamp unless -D flag was given */
    if (uO.D_flag <= 1) {
        ush dos_time = (ush)( G.lrec.last_mod_dos_datetime        & 0xffff);
        ush dos_date = (ush)((G.lrec.last_mod_dos_datetime >> 16) & 0xffff);

        t.tm_sec   = ((dos_time >>  0) & 0x1f) << 1;   /* 2-second units */
        t.tm_min   =  (dos_time >>  5) & 0x3f;
        t.tm_hour  =  (dos_time >> 11) & 0x1f;
        t.tm_mday  =  (dos_date >>  0) & 0x1f;
        t.tm_mon   = ((dos_date >>  5) & 0x0f) - 1;    /* 0-based month  */
        t.tm_year  = ((dos_date >>  9) & 0x7f) + 80;   /* years from 1900 */
        t.tm_isdst = 0;                                 /* no DST on CP/M  */

        ub.modtime = ub.actime = mktime(&t);
        if (ub.modtime != (time_t)-1)
            utime(G.filename, &ub);
    }

    /* Restore read-only attribute (bit 0 of external_file_attributes) */
    chmod(G.filename, (G.pInfo->file_attr & 1) ? 0444 : 0666);

    return PK_OK;

} /* end function close_outfile() */


#ifndef SFX

/*************************/
/* Function dateformat() */
/*************************/

int dateformat()
{
    return DF_DMY;  /* CP/M-86 has no locale API; use day/month/year default */
}


/************************/
/*  Function version()  */
/************************/

void version(__G)
    __GDEF
{
    int len;

    len = sprintf((char *)slide, LoadFarString(CompiledWith),
        "Open Watcom", "",
        "CP/M-86", " (16-bit)",
#ifdef __DATE__
        " on ", __DATE__
#else
        "", ""
#endif
    );

    (*G.message)((zvoid *)&G, slide, (ulg)len, 0);

} /* end function version() */

#endif /* !SFX */


/*---------------------------------------------------------------------------
    CP/M-86 supplemental stubs and implementations.
  ---------------------------------------------------------------------------*/

/***********************/
/*  Function getch()   */
/***********************/

/* Non-echo console character input via BDOS C_READ (fn 1).
   Used by getp() in ttyio.c for password prompting. */

int getch(void)
{
    return (int)_cpm_conin();

} /* end function getch() */


/************************/
/* Function stamp_file() */
/************************/

#ifdef TIMESTAMP

int stamp_file(fname, modtime)
    ZCONST char *fname;
    time_t modtime;
/*
 * Set the modification timestamp of the named file.  Called by process.c
 * when restoring directory timestamps after extraction.
 */
{
    struct utimbuf ub;
    ub.modtime = ub.actime = modtime;
    return utime(fname, &ub);

} /* end function stamp_file() */

#endif /* TIMESTAMP */


/************************/
/* Function fillinbuf() */
/************************/

/* Stub for fillinbuf when AES/ZLIB features are compiled out.
   fileio.c only defines it when USE_ZLIB || USE_BZIP2 || ... || !NO_AES.
   extract.c calls it unconditionally, so we provide a no-op stub here. */

#if !defined(USE_ZLIB) && !defined(USE_BZIP2) && !defined(USE_LZMA) && \
    !defined(USE_XZ) && !defined(USE_ZSTD) && !defined(USE_WAVP) && \
    (defined(NO_AES) || defined(FUNZIP))

int fillinbuf(__G)
    __GDEF
{
    if (G.mem_mode ||
        (G.incnt = read(G.zipfd, (char *)G.inbuf, INBUFSIZ)) <= 0)
        return 0;
    G.cur_zipfile_bufstart += INBUFSIZ;
    G.inptr = G.inbuf;
    G.incnt -= (G.inptr - G.inbuf);
    return G.incnt;

} /* end function fillinbuf() */

#endif /* !USE_ZLIB && ... && (NO_AES || FUNZIP) */


/********************************/
/* Function ef_scan_for_wzaes() */
/* Function wzaes_overhead()    */
/********************************/

/* wzaes.c is compiled #ifndef NO_AES, so its functions are absent when
   -DNO_AES is set.  list.c and zipinfo.c call them unconditionally to
   detect WZ-AES (method 99) entries.  These stubs report "not AES". */

int ef_scan_for_wzaes(ef_buf, ef_len, pvers, pstrength, pmethod)
    ZCONST uch *ef_buf;
    unsigned ef_len;
    unsigned *pvers;
    unsigned *pstrength;
    unsigned *pmethod;
{
    (void)ef_buf; (void)ef_len; (void)pvers; (void)pstrength; (void)pmethod;
    return 0;   /* 0 = not a WZ-AES entry */
}

unsigned wzaes_overhead(strength)
    unsigned strength;
{
    (void)strength;
    return 0;
}


/*******************************/
/* Function zip99_lzfse_probe() */
/*******************************/

/* Stub: CP/M-86 never encounters LZFSE-compressed entries; always return 0
   (not LZFSE).  Avoids linking the full lzfse.c decoder. */

int zip99_lzfse_probe(zipfn, rel_offset, extra_bytes, ziplen)
    ZCONST char *zipfn;
    zoff_t rel_offset;
    zoff_t extra_bytes;
    zoff_t ziplen;
{
    (void)zipfn; (void)rel_offset; (void)extra_bytes; (void)ziplen;
    return 0;

} /* end function zip99_lzfse_probe() */

