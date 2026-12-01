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

#ifndef OUTPUT_FIELDS_H
#define OUTPUT_FIELDS_H

#include "outwire.h"
#include "fmtout.h"

enum job_ui_index {
    JOB_UI_JOBID,
    JOB_UI_JOBINDEX,
    JOB_UI_USER,
    JOB_UI_STAT,
    JOB_UI_QUEUE,
    JOB_UI_FROM_HOST,
    JOB_UI_EXEC_HOST,
    JOB_UI_JOB_NAME,
    JOB_UI_SUBMIT_TIME,
    JOB_UI_PROJ_NAME,
    JOB_UI_CPU_USED,
    JOB_UI_MEM,
    JOB_UI_SWAP,
    JOB_UI_MAX_MEM,
    JOB_UI_AVG_MEM,
    JOB_UI_PIDS,
    JOB_UI_START_TIME,
    JOB_UI_FINISH_TIME,
    JOB_UI_EXIT_CODE,
    OUTPUT_JOB_FIELDS_COUNT
};

enum host_ui_index {
    HOST_UI_HOST_NAME,
    HOST_UI_STATUS,
    HOST_UI_JL_U,
    HOST_UI_MAX,
    HOST_UI_NJOBS,
    HOST_UI_RUN,
    HOST_UI_SSUSP,
    HOST_UI_USUSP,
    HOST_UI_RSV,
    HOST_UI_DISPATCH_WINDOW,
    HOST_UI_AVAILABLE_MEM,
    HOST_UI_RESERVED_MEM,
    HOST_UI_TOTAL_MEM,
    OUTPUT_HOST_FIELDS_COUNT
};

enum queue_ui_index {
    QUEUE_UI_QUEUE_NAME,
    QUEUE_UI_DESCRIPTION,
    QUEUE_UI_PRIORITY,
    QUEUE_UI_STATUS,
    QUEUE_UI_MAX,
    QUEUE_UI_JL_U,
    QUEUE_UI_JL_P,
    QUEUE_UI_JL_H,
    QUEUE_UI_NJOBS,
    QUEUE_UI_PEND,
    QUEUE_UI_RUN,
    QUEUE_UI_SUSP,
    QUEUE_UI_RSV,
    QUEUE_UI_USUSP,
    QUEUE_UI_SSUSP,
    QUEUE_UI_NICE,
    QUEUE_UI_HOSTS,
    QUEUE_UI_RES_REQ,
    QUEUE_UI_MAX_CORELIMIT,
    QUEUE_UI_MAX_CPULIMIT,
    QUEUE_UI_DEFAULT_CPULIMIT,
    QUEUE_UI_MAX_DATALIMIT,
    QUEUE_UI_DEFAULT_DATALIMIT,
    QUEUE_UI_MAX_FILELIMIT,
    QUEUE_UI_MAX_MEMLIMIT,
    QUEUE_UI_DEFAULT_MEMLIMIT,
    QUEUE_UI_MAX_PROCESSLIMIT,
    QUEUE_UI_DEFAULT_PROCESSLIMIT,
    QUEUE_UI_MAX_STACKLIMIT,
    QUEUE_UI_MAX_SWAPLIMIT,
    QUEUE_UI_MAX_TASKLIMIT,
    QUEUE_UI_MIN_TASKLIMIT,
    QUEUE_UI_DEFAULT_TASKLIMIT,
    OUTPUT_QUEUE_FIELDS_COUNT
};

enum lim_ui_index {
    LIM_UI_HOST_NAME,
    LIM_UI_TYPE,
    LIM_UI_MODEL,
    LIM_UI_CPUF,
    LIM_UI_NCPUS,
    LIM_UI_MAXMEM,
    LIM_UI_MAXSWP,
    LIM_UI_SERVER,
    LIM_UI_RESOURCES,
    LIM_UI_MAXTMP,
    LIM_UI_NPROCS,
    LIM_UI_RUN_WINDOWS,
    OUTPUT_LIM_FIELDS_COUNT
};

extern const struct fmt_field_def output_job_fields[OUTPUT_JOB_FIELDS_COUNT];
extern const struct fmt_field_def output_host_fields[OUTPUT_HOST_FIELDS_COUNT];
extern const struct fmt_field_def output_queue_fields[OUTPUT_QUEUE_FIELDS_COUNT];
extern const struct fmt_field_def output_lim_fields[OUTPUT_LIM_FIELDS_COUNT];

#define OUTPUT_FIELD_COUNT(table) ((int)(sizeof(table) / sizeof((table)[0])))
/* Compatibility entry points accepting canonical names or aliases. */
void fmt_named_schema(const char *, const struct fmt_field_def *, int,
                      struct output_schema *);

#endif
