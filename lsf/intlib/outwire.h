/*
 * Copyright (C) 2026 Bytedance Ltd. and/or its affiliates
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of version 2 of the GNU General Public License as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA
 *
 */

#ifndef OUTWIRE_H
#define OUTWIRE_H

/* Wire indices are append-only within each object type. */

enum job_wire_index {
    JOB_OUTPUT_USER = 0,
    JOB_OUTPUT_STAT = 1,
    JOB_OUTPUT_QUEUE = 2,
    JOB_OUTPUT_FROM_HOST = 3,
    JOB_OUTPUT_EXEC_HOST = 4,
    JOB_OUTPUT_JOB_NAME = 5,
    JOB_OUTPUT_SUBMIT_TIME = 6,
    JOB_OUTPUT_PROJ_NAME = 7,
    JOB_OUTPUT_CPU_USED = 8,
    JOB_OUTPUT_MEM = 9,
    JOB_OUTPUT_SWAP = 10,
    JOB_OUTPUT_PIDS = 11,
    JOB_OUTPUT_START_TIME = 12,
    JOB_OUTPUT_FINISH_TIME = 13,
    JOB_OUTPUT_EXIT_CODE = 14,
    JOB_OUTPUT_REASONS = 15,
    JOB_OUTPUT_MAX_MEM = 16,
    JOB_OUTPUT_AVG_MEM = 17,
    JOB_OUTPUT_HOST_SPEC = 18,
    JOB_WIRE_COUNT
};

enum host_wire_index {
    HOST_OUTPUT_HOST_NAME = 0,
    HOST_OUTPUT_STATUS = 1,
    HOST_OUTPUT_JL_U = 2,
    HOST_OUTPUT_MAX = 3,
    HOST_OUTPUT_NJOBS = 4,
    HOST_OUTPUT_RUN = 5,
    HOST_OUTPUT_SSUSP = 6,
    HOST_OUTPUT_USUSP = 7,
    HOST_OUTPUT_RSV = 8,
    HOST_OUTPUT_DISPATCH_WINDOW = 9,
    HOST_OUTPUT_LOAD = 10,
    HOST_WIRE_COUNT
};

enum queue_wire_index {
    QUEUE_OUTPUT_QUEUE_NAME = 0,
    QUEUE_OUTPUT_DESCRIPTION = 1,
    QUEUE_OUTPUT_PRIORITY = 2,
    QUEUE_OUTPUT_STATUS = 3,
    QUEUE_OUTPUT_MAX = 4,
    QUEUE_OUTPUT_JL_U = 5,
    QUEUE_OUTPUT_JL_P = 6,
    QUEUE_OUTPUT_JL_H = 7,
    QUEUE_OUTPUT_NJOBS = 8,
    QUEUE_OUTPUT_PEND = 9,
    QUEUE_OUTPUT_RUN = 10,
    QUEUE_OUTPUT_RSV = 11,
    QUEUE_OUTPUT_USUSP = 12,
    QUEUE_OUTPUT_SSUSP = 13,
    QUEUE_OUTPUT_NICE = 14,
    QUEUE_OUTPUT_HOSTS = 15,
    QUEUE_OUTPUT_RES_REQ = 16,
    QUEUE_OUTPUT_MAX_CORELIMIT = 17,
    QUEUE_OUTPUT_MAX_CPULIMIT = 18,
    QUEUE_OUTPUT_DEFAULT_CPULIMIT = 19,
    QUEUE_OUTPUT_MAX_DATALIMIT = 20,
    QUEUE_OUTPUT_DEFAULT_DATALIMIT = 21,
    QUEUE_OUTPUT_MAX_FILELIMIT = 22,
    QUEUE_OUTPUT_MAX_MEMLIMIT = 23,
    QUEUE_OUTPUT_DEFAULT_MEMLIMIT = 24,
    QUEUE_OUTPUT_MAX_PROCESSLIMIT = 25,
    QUEUE_OUTPUT_DEFAULT_PROCESSLIMIT = 26,
    QUEUE_OUTPUT_MAX_STACKLIMIT = 27,
    QUEUE_OUTPUT_MAX_SWAPLIMIT = 28,
    QUEUE_OUTPUT_MAX_TASKLIMIT = 29,
    QUEUE_OUTPUT_MIN_TASKLIMIT = 30,
    QUEUE_OUTPUT_DEFAULT_TASKLIMIT = 31,
    QUEUE_WIRE_COUNT
};

enum lim_wire_index {
    LIM_OUTPUT_HOST_NAME = 0,
    LIM_OUTPUT_TYPE = 1,
    LIM_OUTPUT_MODEL = 2,
    LIM_OUTPUT_MAX_CPUS = 3,
    LIM_OUTPUT_MAX_MEM = 4,
    LIM_OUTPUT_MAX_SWAP = 5,
    LIM_OUTPUT_SERVER = 6,
    LIM_OUTPUT_RESOURCES = 7,
    LIM_OUTPUT_MAX_TMP = 8,
    LIM_OUTPUT_WINDOWS = 9,
    LIM_WIRE_COUNT
};

#define OUTPUT_SCHEMA_MAX2(a, b) ((int)(a) > (int)(b) ? (int)(a) : (int)(b))
#define OUTPUT_SCHEMA_MAX_FIELDS \
    OUTPUT_SCHEMA_MAX2(OUTPUT_SCHEMA_MAX2(JOB_WIRE_COUNT, HOST_WIRE_COUNT), \
                       OUTPUT_SCHEMA_MAX2(QUEUE_WIRE_COUNT, LIM_WIRE_COUNT))

struct output_schema {
    int count;
    int index[OUTPUT_SCHEMA_MAX_FIELDS];
};

typedef char output_schema_capacity_check[
    (OUTPUT_SCHEMA_MAX_FIELDS >= (int)JOB_WIRE_COUNT &&
     OUTPUT_SCHEMA_MAX_FIELDS >= (int)HOST_WIRE_COUNT &&
     OUTPUT_SCHEMA_MAX_FIELDS >= (int)QUEUE_WIRE_COUNT &&
     OUTPUT_SCHEMA_MAX_FIELDS >= (int)LIM_WIRE_COUNT) ? 1 : -1];

static inline int
output_has(const struct output_schema *schema, int index)
{
    int i;
    for (i = 0; i < schema->count && schema->index[i] <= index; i++)
        if (schema->index[i] == index)
            return 1;
    return 0;
}

static inline int
output_contains(const struct output_schema *reply, const struct output_schema *request)
{
    int i;

    for (i = 0; i < request->count; i++)
        if (!output_has(reply, request->index[i]))
            return 0;
    return 1;
}

/* Callers add known domain members to a validated or empty schema. */
static inline void
output_add(struct output_schema *schema, int index)
{
    int i;
    if (!schema || index < 0 || schema->count < 0 ||
        schema->count > OUTPUT_SCHEMA_MAX_FIELDS)
        return;
    i = schema->count;
    while (i > 0 && schema->index[i - 1] > index)
        i--;
    if (i == 0 || schema->index[i - 1] != index) {
        int j;
        if (schema->count >= OUTPUT_SCHEMA_MAX_FIELDS)
            return;
        for (j = schema->count; j > i; j--)
            schema->index[j] = schema->index[j - 1];
        schema->index[i] = index;
        schema->count++;
    }
}

#endif
