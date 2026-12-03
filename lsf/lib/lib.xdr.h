/* $Id: lib.xdr.h 397 2007-11-26 19:04:00Z mblack $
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

#ifndef LIB_XDR_H
#define LIB_XDR_H
#include <stddef.h>
#include <stdint.h>
#include "lib.hdr.h"

/* chanRpc_ accepts this many payload bytes. Bound decoder-owned storage too. */
#define LSF_MAX_FRAME_BODY (1U << 28)
#define XDR_QUERY_MEMORY_LIMIT LSF_MAX_FRAME_BODY

enum xdr_reply_error {
    XDR_REPLY_INVALID = -1,
    XDR_REPLY_TOO_LARGE = -2,
    XDR_REPLY_NO_MEMORY = -3
};

extern int xdr_encodeReply(char **, char *, struct LSFHeader *,
                           bool_t (*)(), size_t);
extern bool_t xdr_has_elements(XDR *, size_t, size_t);
extern bool_t xdr_budget_take(size_t *, size_t, size_t);

extern bool_t xdr_time_t (XDR *, time_t *);
#include "../intlib/outwire.h"
extern bool_t xdr_o_schema(XDR *, struct output_schema *, int);

enum xdr_o_type {
    XDR_O_INT,
    XDR_O_SHORT,
    XDR_O_FLOAT,
    XDR_O_STRING,
    XDR_O_TIME,
    XDR_O_CUSTOM
};

struct xdr_o_field {
    size_t offset;
    enum xdr_o_type type;
    bool_t (*codec)(XDR *, void *);
};

extern bool_t xdr_o_field(XDR *, void *, const struct xdr_o_field *);
extern bool_t xdr_lsfRusage(XDR *, struct lsfRusage *);
extern bool_t xdr_lvector(XDR *, float *, int);
extern bool_t xdr_array_string(XDR *, char **, int, int);
extern bool_t xdr_var_string(XDR *, char **);
extern bool_t xdr_stringLen(XDR *, struct stringLen *, struct LSFHeader *);
extern bool_t xdr_lenData(XDR *, struct lenData *);
extern bool_t xdr_lsfLimit (XDR *, struct lsfLimit *, struct LSFHeader *);
extern bool_t xdr_portno (XDR *, u_short *);
extern bool_t xdr_address (XDR *, u_int *);
extern int getXdrStrlen (char *);

#endif
