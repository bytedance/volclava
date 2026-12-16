/* $Id: lib.words.c 397 2007-11-26 19:04:00Z mblack $
 * Copyright (C) 2007 Platform Computing Inc
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of version 2 of the GNU General Public License as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.

 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA
 *
 */
#include "lib.h"
#include "lproto.h"
#include <fcntl.h>
#include <unistd.h>

char *
getNextLine_(FILE *fp, int confFormat)
{
    int dummy = 0;
    return (getNextLineC_(fp, &dummy, confFormat));
}

char *
getNextWord_(char **line)
{
    static char word[4*MAXLINELEN];
    char *wordp = word;

    while(isspace(**line))
        (*line)++;

    while(**line && !isspace(**line))
        *wordp++ = *(*line)++;

    if (wordp == word)
        return(NULL);

    *wordp = '\0';
    return(word);
}

char *
getNextWord1_(char **line)
{
    static char word[4*MAXLINELEN];
    char *wordp = word;



    while(isspace(**line))
        (*line)++;


    while (**line && !isspace(**line)&& (**line != ',')
           && (**line != ']')&& (**line != '['))
        *wordp++ = *(*line)++;

    if (wordp == word)

        return(NULL);


    *wordp = '\0';
    return(word);

}

static int charInSet(char c, const char *set)
{
    while (*set != '\0') {
        if (c == *set) {
            return TRUE;
        }
        set++;
    }
    return FALSE;
}

char *
getNextWordSet(char **line, const char *set)
{
    static char word[4*MAXLINELEN];
    char *wordp = word;


    while(charInSet(**line, set))
        (*line)++;


    while (**line && !charInSet(**line, set))
        *wordp++ = *(*line)++;

    if (wordp == word)

        return(NULL);


    *wordp = '\0';
    return(word);

}

char *
getNextValueQ_(char **line, char ch1, char ch2)
{
    char *sp, str[4];
    static char *value;
    int valuelen;

    lserrno = LSE_NO_ERR;
    sp = getNextWord_(line);
    if (!sp)
        return NULL;

    if (sp[0] != ch1)
        return sp;




    sprintf(str, "%c", ch1);
    if (strcmp(sp, str) == 0) {
        sp = getNextWord_(line);
        if (sp == NULL) {
            lserrno = LSE_CONF_SYNTAX;
            return (NULL);
        }
    } else
        sp++;


    if (value != NULL)
        free(value);
    if (strlen(sp) > MAXLINELEN) {
        valuelen = 2 * strlen(sp);
        value = malloc(valuelen);
    } else {
        value = malloc(MAXLINELEN);
        valuelen = MAXLINELEN;
    }

    if (value == NULL) {
        lserrno = LSE_MALLOC;
        return (NULL);
    }
    strcpy(value, sp);
    sp = strchr(value, ch2);
    if (sp != NULL) {
        *sp = '\0';
        return value;
    }

    sprintf(str, "%c", ch2);
    while ((sp = getNextWord_(line)) != NULL) {
        if (strcmp(sp, str) == 0)
            return value;

        if (strlen(value)+strlen(sp)+2 > valuelen-1) {
            char *newvp;
            newvp = myrealloc(value, valuelen+strlen(sp)+MAXLINELEN);
            if (newvp == NULL)
                return value;
            value = newvp;
            valuelen += MAXLINELEN;
        }

        strcat(value, " ");
        strcat(value, sp);
        sp = strrchr(value, ch2);
        if (sp != NULL) {
            *sp = '\0';
            return value;
        }
    }


    FREEUP(value);
    lserrno = LSE_CONF_SYNTAX;
    return NULL;

}

int
stripQStr (char *q, char *str)
{
    char *fr = q;

    for (; *q != '"' && *q != '\0'; q++);
    if (*q == '\0')
        return (-1);

    for (q++; *q != '\0'; q++, str++) {
        if (*q == '"') {
            if (*(q+1) == '"')
                q++;
            else {
                *str = '\0';
                break;
            }
        }
        *str = *q;
    }

    if (*q == '\0')
        return (-1);
    return (q-fr+1);
}

int
addQStr (FILE *log_fp, char *str)
{
    int j = 1;

    if (str == NULL) { 
        str = "";
    }

    if (putc (' ', log_fp) == EOF)
        return -1;
    if (putc ('"', log_fp) == EOF)
        return -1;
    for (; *str != '\0'; str++, j++) {
        if (*str == '"')
            if (putc ('"', log_fp) == EOF)
                return -1;
        if (putc (*str, log_fp) == EOF)
            return -1;
    }
    if (putc ('"', log_fp) == EOF)
        return -1;

    return 0;
}

char *
getNextLineD_(FILE *fp, int *LineCount, int confFormat)
{
    static char *line = NULL;
    int cin, lpos, oneChar, cinBslash;
    int linesize = MAXLINELEN;
    int quotes = 0;

    lserrno = LSE_NO_ERR;

    oneChar = -1;

    if (line != NULL)
        FREEUP (line);

    line = calloc(1, MAXLINELEN);
    if (line == NULL) {
        lserrno = LSE_MALLOC;
        return (NULL);
    }


        lpos = 0;
        while ((cin = getc(fp)) != EOF) {

            if (cin == '\n') {
                *LineCount += 1;
                break;
            }
            if (cin == '"') {
                if (quotes == 0)
                    quotes++;
                else
                    quotes--;
            }
            if (confFormat && cin == '#' && quotes == 0) {

                while ((cin = getc(fp)) != EOF)
                    if (cin == '\n') {
                        *LineCount += 1;
                        break;
                    }
                break;
            }


            if (confFormat && cin == '\\') {
                cinBslash = cin;
                if ((cin = getc(fp)) == EOF)
                    break;

                if (cin == '\n')
                    *LineCount += 1;
                else if (!isspace(cin)) {

                    if (lpos < linesize - 1)
                        line[lpos++] = cinBslash;
                    else {
                        char *sp;
                        linesize += MAXLINELEN;
                        sp = myrealloc(line, linesize);
                        if (sp == NULL)
                            break;
                        line = sp;
                        line[lpos++] = cinBslash;
                    }
                }
            }


            if (isspace(cin))
                cin = ' ';


            if (lpos < linesize - 1)
                line[lpos++] = cin;
            else {
                char *sp;
                linesize += MAXLINELEN;
                sp = myrealloc(line, linesize);
                if (sp == NULL)
                    break;
                line = sp;
                line[lpos++] = cin;
            }
        }

        if (lpos == 1)
            oneChar = 1;


        while(lpos > 0 && (line[--lpos] == ' '))
            ;

    if ((cin != EOF) || (oneChar == 1) || (cin == EOF && lpos > 0)) {
        // If we reached EOF but still have content, this is the last line
        // which doesn't end with a newline - increment line count
        if (cin == EOF && lpos > 0) {
            *LineCount += 1;
        }
        line[++lpos] = '\0';
        return(line);
    }

    return(NULL);
}

char *
getNextLineC_(FILE *fp, int *LineCount, int confFormat)
{
    char *nextLine;
    char *sp;

    nextLine = getNextLineD_(fp, LineCount, confFormat);

    if (nextLine == NULL)
        return NULL;



    for (sp=nextLine; *sp != '\0'; sp++)
        if (*sp != ' ')
            return (nextLine);


    return (getNextLineC_(fp, LineCount, confFormat));

}

int
getTotalLine(char *filepath)
{
    int lineNum = 0;
    int LineCount = 0;
    char *line;
    FILE *file;

    file = fopen(filepath, "r");
    while ((line = getNextLineC_(file, &LineCount, TRUE)) != NULL){
        lineNum++;
    }
    fclose(file);
    return lineNum;
}

/* Default read() chunk size when bufSize is 0. */
#define LS_BUFLINE_DEF_BUF_SZ  (64 * 1024)

/* mbatchd execs while a reader is open; keep the fd out of children. */
#ifdef O_CLOEXEC
#define LS_O_CLOEXEC    O_CLOEXEC
#else
#define LS_O_CLOEXEC    0
#endif

/* Fold a line as getNextLineD_() does: isspace() becomes ' ', trailing
 * spaces are dropped.  Callers hand the line to the same parsers. */
static void
buflineFold(char *line, size_t len)
{
    size_t i;

    for (i = 0; i < len; i++) {
        if (isspace((unsigned char) line[i]))
            line[i] = ' ';
    }

    while (len > 0 && line[len - 1] == ' ')
        len--;

    line[len] = '\0';
}

/********************************************************************************
 * ls_openbufline_
 * Description：
 *     Open a file read-only (O_RDONLY) and return a handle for reading
 *     it line by line with big read() chunks.
 *
 * Input:
 *     path    [in] file to open
 *     bufSize [in] read() chunk size in bytes; 0 means the default
 *                  (LS_BUFLINE_DEF_BUF_SZ); longer lines are handled by
 *                  growing the buffer on demand
 *
 * Return:
 *     Reader handle on success; NULL on failure (errno from
 *     open()/malloc()).
 ********************************************************************************/
struct fdHandler *
ls_openbufline_(const char *path, size_t bufSize)
{
    struct fdHandler *rd;
    int fd;

    if (bufSize == 0)
        bufSize = LS_BUFLINE_DEF_BUF_SZ;

    if ((fd = open(path, O_RDONLY | LS_O_CLOEXEC)) < 0)
        return NULL;

    if ((rd = calloc(1, sizeof(struct fdHandler))) == NULL) {
        close(fd);
        return NULL;
    }

    /* one extra byte so the last line can always be NUL-terminated */
    if ((rd->buf = malloc(bufSize + 1)) == NULL) {
        close(fd);
        free(rd);
        return NULL;
    }

    rd->fd = fd;
    rd->bufSize = bufSize;

    return rd;
}

/********************************************************************************
 * ls_getbufline_
 * Description：
 *     Return the next line of a file opened by ls_openbufline_().  The
 *     trailing '\n' is not part of the returned string.  The returned
 *     pointer is valid until the next call on the same handle.
 *
 * Input:
 *     rd [in/out] reader handle returned by ls_openbufline_()
 *
 * Return:
 *     Pointer to the next line; NULL at end of file or on failure
 *     (rd->err holds errno on failure, 0 on clean EOF).  The line is
 *     folded like getNextLineD_() folds it.
 ********************************************************************************/
char *
ls_getbufline_(struct fdHandler *rd)
{
    char    *line;
    char    *nl;
    char    *newbuf;
    size_t   newSize;
    ssize_t  nread;

    if (rd == NULL || rd->fd < 0 || rd->err != 0)
        return NULL;

    for (;;) {

        if (rd->scanOff < rd->dataLen) {
            nl = memchr(rd->buf + rd->scanOff, '\n',
                        rd->dataLen - rd->scanOff);
            if (nl != NULL) {
                line = rd->buf + rd->scanOff;
                *nl = '\0';
                rd->scanOff = (nl - rd->buf) + 1;
                buflineFold(line, nl - line);
                return line;
            }
        }

        if (rd->eof) {
            if (rd->scanOff < rd->dataLen) {
                /* final line without a trailing '\n' */
                line = rd->buf + rd->scanOff;
                rd->buf[rd->dataLen] = '\0';
                rd->scanOff = rd->dataLen;
                buflineFold(line, rd->dataLen - (line - rd->buf));
                return line;
            }
            return NULL;
        }

        /* No complete line in the buffer: compact the unparsed tail to
         * the front so a line spanning two read() chunks is reassembled. */
        if (rd->scanOff > 0) {
            rd->dataLen -= rd->scanOff;
            memmove(rd->buf, rd->buf + rd->scanOff, rd->dataLen);
            rd->scanOff = 0;
        }

        /* Buffer full and still no '\n': the line is longer than the
         * buffer (or the chunk size divides the file size exactly);
         * grow the buffer and keep reading. */
        if (rd->dataLen == rd->bufSize) {
            newSize = rd->bufSize * 2;
            if ((newbuf = realloc(rd->buf, newSize + 1)) == NULL) {
                rd->err = ENOMEM;
                return NULL;
            }
            rd->buf = newbuf;
            rd->bufSize = newSize;
        }

        nread = read(rd->fd, rd->buf + rd->dataLen,
                     rd->bufSize - rd->dataLen);
        if (nread < 0) {
            if (errno == EINTR)
                continue;
            rd->err = errno;
            return NULL;
        }
        if (nread == 0)
            rd->eof = TRUE;
        else
            rd->dataLen += nread;
    }
}

/********************************************************************************
 * ls_closebufline_
 * Description：
 *     Close the file and free the buffer of a reader opened by
 *     ls_openbufline_().
 *
 * Input:
 *     rd [in] reader handle; NULL is ignored
 *
 * Return:
 *     None
 ********************************************************************************/
void
ls_closebufline_(struct fdHandler *rd)
{
    if (rd == NULL)
        return;

    if (rd->fd >= 0)
        close(rd->fd);

    free(rd->buf);
    free(rd);
}

void
subNewLine_(char* instr) {
    int i, k, strlength;

    if ( instr && (strlength = strlen(instr))) {
        for ( i = strlength-1; i >= 0; i--) {
            if( instr[i] == '\n' ) {
                for( k = i; k < strlength; k++ ) {
                    instr[k] = instr[k+1];
                }
            }
        }
    }
}

/* Get the next meaningful line from the configuration
 * file, meaningful is a line that is not isspace()
 * and that does not start with a comment # character.
 */
char *
nextline_(FILE *fp)
{
    static char  buf[BUFSIZ];
    char         *p;

    p = NULL;
    while (fgets(buf, BUFSIZ, fp)) {
        p = buf;
        while (isspace(*p))
            ++p;
        if (*p == '#'
            || *p == 0) {
	    /* If this is the last or only
	     * line do not return the
	     * previous buffer to the caller.
	     */
	    p = NULL;
            continue;
	}
        break;
    }

    return(p);

} /* nextline_() */
