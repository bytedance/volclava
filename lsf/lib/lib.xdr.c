/*
 * Copyright (C) 2021-2025 Bytedance Ltd. and/or its affiliates
 * Copyright (C) David Bigagli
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

#include <limits.h>
#include "lib.h"
#include "lib.xdr.h"
#include "lproto.h"

/* encodeHdr()
 * Pack the header into 16 4 unsigned integers,
 * if we don't pack xdr would align the shorts
 * into int and we 24 bytes instead of 16. Big deal?
 */
static void
encodeHdr(unsigned int *word1,
          unsigned int *word2,
          unsigned int *word3,
          unsigned int *word4,
          struct LSFHeader *header)
{
    *word1 = header->refCode;
    *word1 = *word1 << 16;
    *word1 = *word1 | (header->opCode & 0x0000FFFF);
    *word2 = header->length;
    *word3 = header->version;
    *word3 = *word3 << 16;
    *word3 = *word3 | (header->reserved & 0x0000FFFF);
    *word4 = header->reserved0;
}

bool_t
xdr_LSFHeader(XDR *xdrs, struct LSFHeader *header)
{
    /* openlava 2.0 header encode and
     * decode operations.
     */
    unsigned int word1;
    unsigned int word2;
    unsigned int word3;
    unsigned int word4;

    if (xdrs->x_op == XDR_ENCODE) {
        encodeHdr(&word1, &word2, &word3, &word4, header);
    }

    if (! xdr_u_int(xdrs, &word1)
        || !xdr_u_int(xdrs, &word2)
        || !xdr_u_int(xdrs, &word3)
        || !xdr_u_int(xdrs, &word4))
        return FALSE;

    if (xdrs->x_op == XDR_DECODE) {
        header->refCode = word1 >> 16;
        header->opCode = word1 & 0xFFFF;
        header->length = word2;
        header->version = word3 >> 16;
        header->reserved = word3 & 0xFFFF;
        header->reserved0 = word4;
    }

    return TRUE;
}


bool_t
xdr_packLSFHeader (char *buf, struct LSFHeader *header)
{
    XDR xdrs;
    char hdrBuf[LSF_HEADER_LEN];

    xdrmem_create(&xdrs, hdrBuf, LSF_HEADER_LEN, XDR_ENCODE);

    if (!xdr_LSFHeader(&xdrs, header)) {
        lserrno = LSE_BAD_XDR;
        xdr_destroy(&xdrs);
        return FALSE;
    }

    memcpy(buf, hdrBuf, XDR_GETPOS(&xdrs));
    xdr_destroy(&xdrs);

    return TRUE;
}

bool_t
xdr_encodeMsg(XDR *xdrs,
              char *data,
              struct LSFHeader *hdr,
              bool_t (*xdr_func)(),
              int options,
              struct lsfAuth *auth)
{
    int len;

    if (!XDR_SETPOS(xdrs, LSF_HEADER_LEN))
        return FALSE;

    hdr->version = VOLCLAVA_VERSION;

    if (auth) {
        if (!xdr_lsfAuth(xdrs, auth, hdr))
            return FALSE;
    }

    if (data) {
        if (!(*xdr_func)(xdrs, data, hdr))
            return FALSE;
    }

    len = XDR_GETPOS(xdrs);
    hdr->length = len - LSF_HEADER_LEN;

    return XDR_SETPOS(xdrs, 0) && xdr_LSFHeader(xdrs, hdr) &&
           XDR_SETPOS(xdrs, len);
}

/* These message decoders use xdrmem, whose x_handy is the unread byte count. */
bool_t
xdr_has_elements(XDR *xdrs, size_t count, size_t minimum)
{
    return xdrs->x_op != XDR_DECODE || !minimum ||
           count <= xdrs->x_handy / minimum;
}

bool_t
xdr_budget_take(size_t *remaining, size_t count, size_t width)
{
    if (width && count > *remaining / width) {
        errno = EMSGSIZE;
        return FALSE;
    }
    *remaining -= count * width;
    return TRUE;
}

/* Count with the real codec, including the seek/backfill of legacy elements. */
struct xdr_reply_size {
    size_t limit, pos;
    int exceeded;
};

static bool_t
replySizeSeek(XDR *xdrs, u_int pos)
{
    struct xdr_reply_size *size = xdrs->x_private;

    if (pos > size->limit) {
        size->exceeded = TRUE;
        return FALSE;
    }
    size->pos = pos;
    return TRUE;
}

static u_int
replySizePosition(XDR *xdrs)
{
    struct xdr_reply_size *size = xdrs->x_private;
    return size->pos;
}

static bool_t
replySizeBytes(XDR *xdrs, const char *data, u_int length)
{
    struct xdr_reply_size *size = xdrs->x_private;

    if (length > size->limit - size->pos) {
        size->exceeded = TRUE;
        return FALSE;
    }
    size->pos += length;
    return TRUE;
}

static bool_t
replySizeLong(XDR *xdrs, const long *value)
{
    return replySizeBytes(xdrs, NULL, NET_INTSIZE_);
}

static int32_t *
replySizeInline(XDR *xdrs, u_int length)
{
    return NULL;
}

int
xdr_encodeReply(char **packet, char *data, struct LSFHeader *hdr,
                bool_t (*codec)(), size_t payloadLimit)
{
    static const struct xdr_ops sizeOps = {
        .x_putlong = replySizeLong,
        .x_putbytes = replySizeBytes,
        .x_getpostn = replySizePosition,
        .x_setpostn = replySizeSeek,
        .x_inline = replySizeInline
    };
    struct xdr_reply_size size = {0};
    XDR measure = {.x_op = XDR_ENCODE, .x_ops = &sizeOps, .x_private = &size};
    XDR xdrs;
    bool_t ok;

    *packet = NULL;
    size.limit = MIN(payloadLimit, INT_MAX - LSF_HEADER_LEN) + LSF_HEADER_LEN;
    errno = 0;
    if (!xdr_encodeMsg(&measure, data, hdr, codec, 0, NULL))
        return size.exceeded || errno == EMSGSIZE ? XDR_REPLY_TOO_LARGE :
               errno == ENOMEM ? XDR_REPLY_NO_MEMORY : XDR_REPLY_INVALID;

    *packet = malloc(size.pos);
    if (!*packet)
        return XDR_REPLY_NO_MEMORY;
    xdrmem_create(&xdrs, *packet, size.pos, XDR_ENCODE);
    errno = 0;
    ok = xdr_encodeMsg(&xdrs, data, hdr, codec, 0, NULL) &&
         XDR_GETPOS(&xdrs) == size.pos;
    xdr_destroy(&xdrs);
    if (!ok) {
        FREEUP(*packet);
        return errno == ENOMEM ? XDR_REPLY_NO_MEMORY : XDR_REPLY_INVALID;
    }
    return (int)size.pos;
}

bool_t
xdr_arrayElement(XDR *xdrs,
                 char *data,
                 struct LSFHeader *hdr,
                 bool_t (*xdr_func)(), ...)
{
    va_list ap;
    int nextElementOffset, pos = 0;
    char *cp;

    if (xdrs->x_op != XDR_FREE) {
        pos = XDR_GETPOS(xdrs);

        if (xdrs->x_op == XDR_ENCODE) {
            if (!XDR_SETPOS(xdrs, pos + NET_INTSIZE_))
                return FALSE;
        } else {
            if (!xdr_int(xdrs, &nextElementOffset))
                return (FALSE);
        }
    }

    va_start(ap, xdr_func);
    cp = va_arg(ap, char *);
    va_end(ap);
    if (cp) {
        if (!(*xdr_func)(xdrs, data, hdr, cp))
            return (FALSE);
    } else {
        if (!(*xdr_func)(xdrs, data, hdr))
            return (FALSE);
    }

    if (xdrs->x_op == XDR_FREE)
        return TRUE;

    if (xdrs->x_op == XDR_ENCODE) {
        nextElementOffset = XDR_GETPOS(xdrs) - pos;
        if (!XDR_SETPOS(xdrs, pos) || !xdr_int(xdrs, &nextElementOffset))
            return FALSE;
    }

    return nextElementOffset >= NET_INTSIZE_ &&
           nextElementOffset <= INT_MAX - pos &&
           (u_int)(pos + nextElementOffset) >= XDR_GETPOS(xdrs) &&
           XDR_SETPOS(xdrs, pos + nextElementOffset);
}

bool_t
xdr_array_string(XDR *xdrs, char **astring, int maxlen, int arraysize)
{
    int i, j;
    char line[MAXLINELEN];
    char *sp = line;

    for (i = 0; i < arraysize; i++) {
        if (xdrs->x_op == XDR_FREE) {
            FREEUP(astring[i]);
        } else if (xdrs->x_op == XDR_DECODE) {
            if (! xdr_string(xdrs, &sp, maxlen)
                || (astring[i] = putstr_(sp)) == NULL) {
                for (j = 0; j < i; j++)
                    FREEUP(astring[j]);
                return (FALSE);
            }
        } else {
            if (! xdr_string(xdrs, &astring[i], maxlen))
                return (FALSE);
        }
    }
    return (TRUE);

}

bool_t
xdr_time_t(XDR *xdrs, time_t *t)
{
    int tmp;

    if (xdrs->x_op == XDR_ENCODE)
        tmp = (int) *t;

    if (!xdr_int(xdrs, &tmp))
        return FALSE;

    if (xdrs->x_op == XDR_DECODE)
        *t = (time_t) tmp;

    return TRUE;
}

bool_t
xdr_o_schema(XDR *xdrs, struct output_schema *schema, int limit)
{
    int i, previous = -1;
    if (!xdr_int(xdrs, &schema->count) ||
        schema->count < 0 || schema->count > limit ||
        (size_t)schema->count > sizeof(schema->index) / sizeof(schema->index[0]))
        return FALSE;
    for (i = 0; i < schema->count; i++) {
        int *index = &schema->index[i];
        if (!xdr_int(xdrs, index) || *index <= previous || *index >= limit)
            return FALSE;
        previous = *index;
    }
    return TRUE;
}

bool_t
xdr_o_field(XDR *xdrs, void *row, const struct xdr_o_field *field)
{
    void *value = (char *)row + field->offset;

    switch (field->type) {
    case XDR_O_INT:
        return xdr_int(xdrs, value);
    case XDR_O_SHORT:
        return xdr_short(xdrs, value);
    case XDR_O_FLOAT:
        return xdr_float(xdrs, value);
    case XDR_O_STRING:
        return xdr_var_string(xdrs, value);
    case XDR_O_TIME:
        return xdr_time_t(xdrs, value);
    case XDR_O_CUSTOM:
        return field->codec(xdrs, value);
    }
    return FALSE;
}

int
readDecodeHdr_(int s,
               char *buf,
               int (*readFunc)(),
               XDR *xdrs,
               struct LSFHeader *hdr)
{
    if ((*readFunc)(s, buf, LSF_HEADER_LEN) != LSF_HEADER_LEN) {
        lserrno = LSE_MSG_SYS;
        return -2;
    }

    if (!xdr_LSFHeader(xdrs, hdr)) {
        lserrno = LSE_BAD_XDR;
        return -1;
    }

    return 0;
}

int
readDecodeMsg_(int s,
               char *buf,
               struct LSFHeader *hdr,
               int (*readFunc)(),
                XDR *xdrs,
               char *data,
               bool_t (*xdrFunc)(),
               struct lsfAuth *auth)
{
    if ((*readFunc)(s, buf, hdr->length) != hdr->length) {
        lserrno = LSE_MSG_SYS;
        return -2;
    }

    if (auth) {
        if (!xdr_lsfAuth(xdrs, auth, hdr)) {
            lserrno = LSE_BAD_XDR;
            return -1;
        }
    }

    if (!(*xdrFunc)(xdrs, data, hdr)) {
        lserrno = LSE_BAD_XDR;
        return -1;
    }

    return 0;
}


int
writeEncodeMsg_(int s,
                char *buf,
                int len,
                struct LSFHeader *hdr,
                char *data,
                int (*writeFunc)(),
                bool_t (*xdrFunc)(),
                int options)
{
    XDR xdrs;

    xdrmem_create(&xdrs, buf, len, XDR_ENCODE);

    if (! xdr_encodeMsg(&xdrs, data, hdr, xdrFunc, options, NULL)) {
        lserrno = LSE_BAD_XDR;
        xdr_destroy(&xdrs);
        return -1;
    }

    if ((*writeFunc)(s, buf, XDR_GETPOS(&xdrs)) != XDR_GETPOS(&xdrs)) {
        lserrno = LSE_MSG_SYS;
        xdr_destroy(&xdrs);
        return -2;
    }

    xdr_destroy(&xdrs);

    return 0;
}

int
writeEncodeHdr_(int s, struct LSFHeader *hdr, int (*writeFunc)())
{
    XDR xdrs;
    struct LSFHeader buf;

    initLSFHeader_(&buf);
    hdr->length = 0;
    xdrmem_create(&xdrs, (char *) &buf, LSF_HEADER_LEN, XDR_ENCODE);

    if (!xdr_LSFHeader(&xdrs, hdr)) {
        lserrno = LSE_BAD_XDR;
        xdr_destroy(&xdrs);
        return -1;
    }

    xdr_destroy(&xdrs);

    if ((*writeFunc)(s, (char *) &buf, LSF_HEADER_LEN) != LSF_HEADER_LEN) {
        lserrno = LSE_MSG_SYS;
        return -2;
    }

    return 0;
}


bool_t
xdr_stringLen(XDR *xdrs, struct stringLen *str, struct LSFHeader *Hdr)
{
    if (xdrs->x_op == XDR_DECODE)
        str->name[0] = '\0';

    if (!xdr_string(xdrs, &str->name, str->len))
        return FALSE;

    return TRUE;
}

bool_t
xdr_lsfLimit(XDR *xdrs, struct lsfLimit *limits, struct LSFHeader *hdr)
{
    if (!(xdr_u_int(xdrs, (unsigned int*)&limits->rlim_curl) &&
          xdr_u_int(xdrs, (unsigned int*)&limits->rlim_curh) &&
          xdr_u_int(xdrs, (unsigned int*)&limits->rlim_maxl) &&
          xdr_u_int(xdrs, (unsigned int*)&limits->rlim_maxh)))
        return FALSE;
    return (TRUE);
}

bool_t
xdr_portno(XDR *xdrs, u_short *portno)
{
    uint32_t len = 2;
    char *sp;

    if (xdrs->x_op == XDR_DECODE)
        *portno = 0;

    sp = (char *) portno;

    return (xdr_bytes(xdrs, &sp, &len, len));
}


bool_t
xdr_address (XDR *xdrs, u_int *addr)
{
    uint32_t len = NET_INTSIZE_;
    char *sp;

    if (xdrs->x_op == XDR_DECODE)
        *addr = 0;

    sp = (char *) addr;

    return (xdr_bytes(xdrs, &sp, &len, len));
}



bool_t
xdr_debugReq (XDR *xdrs, struct debugReq  *debugReq,
              struct LSFHeader *hdr)
{
    static char *sp = NULL;
    static char *phostname = NULL;

    sp = debugReq->logFileName;

    if (xdrs->x_op == XDR_DECODE) {
        debugReq->logFileName[0] = '\0';

        if (phostname == NULL) {
            phostname = (char *) malloc (MAXHOSTNAMELEN);
            if (phostname == NULL)
                return (FALSE);
        }
        debugReq->hostName = phostname;
        phostname[0] = '\0';
    }
    else
        phostname = debugReq->hostName;

    if ( ! (xdr_int (xdrs, &debugReq->opCode)
            && xdr_int(xdrs, &debugReq->level)
            && xdr_int(xdrs, &debugReq->logClass)
            && xdr_int(xdrs, &debugReq->options)
            && xdr_string(xdrs, &phostname, MAXHOSTNAMELEN)
            && xdr_string(xdrs, &sp, MAXPATHLEN)))
        return FALSE;

    return TRUE;
}

void
xdr_lsffree(bool_t (*xdr_func)(), char *objp, struct LSFHeader *hdr)
{

    XDR xdrs;

    xdrmem_create(&xdrs, NULL, 0, XDR_FREE);

    (*xdr_func)(&xdrs, objp, hdr);

    xdr_destroy(&xdrs);
}

int
getXdrStrlen(char *s)
{
    int cc;

    if (s == NULL)
        return 4;

    cc = ALIGNWORD_(strlen(s) + 1);

    return cc;
}
