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

 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA
 *
 */

#include "outfields.h"
#include <ctype.h>
#include <string.h>

const struct fmt_field_def output_job_fields[OUTPUT_JOB_FIELDS_COUNT] = {
    [JOB_UI_JOBID] = {"JOBID", "ID", "JOBID", 7, 0, NULL, NULL},
    [JOB_UI_JOBINDEX] = {"JOBINDEX", NULL, "JOBINDEX", 8, 0, NULL, NULL},
    [JOB_UI_USER] = {"USER", NULL, "USER", 7, 0, NULL, (const int[]){JOB_OUTPUT_USER, -1}},
    [JOB_UI_STAT] = {"STAT", NULL, "STAT", 5, 0, NULL, (const int[]){JOB_OUTPUT_STAT, JOB_OUTPUT_REASONS, -1}},
    [JOB_UI_QUEUE] = {"QUEUE", NULL, "QUEUE", 10, 0, NULL, (const int[]){JOB_OUTPUT_QUEUE, -1}},
    [JOB_UI_FROM_HOST] = {"FROM_HOST", NULL, "FROM_HOST", 11, 0, NULL, (const int[]){JOB_OUTPUT_FROM_HOST, -1}},
    [JOB_UI_EXEC_HOST] = {"EXEC_HOST", NULL, "EXEC_HOST", 11, 0, NULL, (const int[]){JOB_OUTPUT_EXEC_HOST, JOB_OUTPUT_STAT, -1}},
    [JOB_UI_JOB_NAME] = {"JOB_NAME", "NAME", "JOB_NAME", 10, FMT_FIELD_KEEP_TAIL, NULL, (const int[]){JOB_OUTPUT_JOB_NAME, -1}},
    [JOB_UI_SUBMIT_TIME] = {"SUBMIT_TIME", NULL, "SUBMIT_TIME", 15, 0, NULL, (const int[]){JOB_OUTPUT_SUBMIT_TIME, -1}},
    [JOB_UI_PROJ_NAME] = {"PROJ_NAME", NULL, "PROJ_NAME", 11, 0, NULL, (const int[]){JOB_OUTPUT_PROJ_NAME, -1}},
    [JOB_UI_CPU_USED] = {"CPU_USED", NULL, "CPU_USED", 10, 0, NULL, (const int[]){JOB_OUTPUT_CPU_USED, JOB_OUTPUT_USAGE_TIME, JOB_OUTPUT_START_TIME, -1}},
    [JOB_UI_MEM] = {"MEM", NULL, "MEM", 15, 0, NULL, (const int[]){JOB_OUTPUT_MEM, JOB_OUTPUT_USAGE_TIME, JOB_OUTPUT_START_TIME, -1}},
    [JOB_UI_SWAP] = {"SWAP", NULL, "SWAP", 15, 0, NULL, (const int[]){JOB_OUTPUT_SWAP, JOB_OUTPUT_USAGE_TIME, JOB_OUTPUT_START_TIME, -1}},
    [JOB_UI_MAX_MEM] = {"MAX_MEM", NULL, "MAX_MEM", 15, 0, NULL, (const int[]){JOB_OUTPUT_MAX_MEM, -1}},
    [JOB_UI_AVG_MEM] = {"AVG_MEM", NULL, "AVG_MEM", 15, 0, NULL, (const int[]){JOB_OUTPUT_AVG_MEM, -1}},
    [JOB_UI_PIDS] = {"PIDS", NULL, "PIDS", 20, 0, NULL, (const int[]){JOB_OUTPUT_PIDS, -1}},
    [JOB_UI_START_TIME] = {"START_TIME", NULL, "START_TIME", 15, 0, NULL, (const int[]){JOB_OUTPUT_START_TIME, -1}},
    [JOB_UI_FINISH_TIME] = {"FINISH_TIME", NULL, "FINISH_TIME", 16, 0, NULL, (const int[]){JOB_OUTPUT_FINISH_TIME, -1}},
    [JOB_UI_EXIT_CODE] = {"EXIT_CODE", NULL, "EXIT_CODE", 10, 0, NULL, (const int[]){JOB_OUTPUT_EXIT_CODE, JOB_OUTPUT_STAT, -1}}};

const struct fmt_field_def output_host_fields[OUTPUT_HOST_FIELDS_COUNT] = {
    [HOST_UI_HOST_NAME] = {"HOST_NAME", "HNAME", "HOST_NAME", 20, 0, NULL, (const int[]){HOST_OUTPUT_HOST_NAME, -1}},
    [HOST_UI_STATUS] = {"STATUS", "STAT", "STATUS", 15, 0, NULL, (const int[]){HOST_OUTPUT_STATUS, -1}},
    [HOST_UI_JL_U] = {"JL_U", "JLU", "JL/U", 8, 0, NULL, (const int[]){HOST_OUTPUT_JL_U, -1}},
    [HOST_UI_MAX] = {"MAX", NULL, "MAX", 8, 0, NULL, (const int[]){HOST_OUTPUT_MAX, -1}},
    [HOST_UI_NJOBS] = {"NJOBS", NULL, "NJOBS", 8, 0, NULL, (const int[]){HOST_OUTPUT_NJOBS, -1}},
    [HOST_UI_RUN] = {"RUN", NULL, "RUN", 8, 0, NULL, (const int[]){HOST_OUTPUT_RUN, -1}},
    [HOST_UI_SSUSP] = {"SSUSP", NULL, "SSUSP", 8, 0, NULL, (const int[]){HOST_OUTPUT_SSUSP, -1}},
    [HOST_UI_USUSP] = {"USUSP", NULL, "USUSP", 8, 0, NULL, (const int[]){HOST_OUTPUT_USUSP, -1}},
    [HOST_UI_RSV] = {"RSV", NULL, "RSV", 8, 0, NULL, (const int[]){HOST_OUTPUT_RSV, -1}},
    [HOST_UI_DISPATCH_WINDOW] = {"DISPATCH_WINDOW", "DISPWIN", "DISPATCH_WINDOW", 50, 0, NULL, (const int[]){HOST_OUTPUT_DISPATCH_WINDOW, -1}},
    [HOST_UI_AVAILABLE_MEM] = {"AVAILABLE_MEM", NULL, "AVAILABLE_MEM", 15, 0, NULL, (const int[]){HOST_OUTPUT_STATUS, HOST_OUTPUT_LOAD, -1}},
    [HOST_UI_RESERVED_MEM] = {"RESERVED_MEM", NULL, "RESERVED_MEM", 15, 0, NULL, (const int[]){HOST_OUTPUT_STATUS, HOST_OUTPUT_LOAD, -1}},
    [HOST_UI_TOTAL_MEM] = {"TOTAL_MEM", NULL, "TOTAL_MEM", 15, 0, NULL, (const int[]){HOST_OUTPUT_STATUS, HOST_OUTPUT_LOAD, -1}}};

const struct fmt_field_def output_queue_fields[OUTPUT_QUEUE_FIELDS_COUNT] = {
    [QUEUE_UI_QUEUE_NAME] = {"QUEUE_NAME", "QNAME", "QUEUE_NAME", 15, 0, NULL, (const int[]){QUEUE_OUTPUT_QUEUE_NAME, -1}},
    [QUEUE_UI_DESCRIPTION] = {"DESCRIPTION", "DESC", "DESCRIPTION", 50, 0, NULL, (const int[]){QUEUE_OUTPUT_DESCRIPTION, -1}},
    [QUEUE_UI_PRIORITY] = {"PRIORITY", "PRIO", "PRIORITY", 10, 0, NULL, (const int[]){QUEUE_OUTPUT_PRIORITY, -1}},
    [QUEUE_UI_STATUS] = {"STATUS", "STAT", "STATUS", 12, 0, NULL, (const int[]){QUEUE_OUTPUT_STATUS, -1}},
    [QUEUE_UI_MAX] = {"MAX", NULL, "MAX", 10, 0, NULL, (const int[]){QUEUE_OUTPUT_MAX, -1}},
    [QUEUE_UI_JL_U] = {"JL_U", "JLU", "JL/U", 10, 0, NULL, (const int[]){QUEUE_OUTPUT_JL_U, -1}},
    [QUEUE_UI_JL_P] = {"JL_P", "JLP", "JL/P", 10, 0, NULL, (const int[]){QUEUE_OUTPUT_JL_P, -1}},
    [QUEUE_UI_JL_H] = {"JL_H", "JLH", "JL/H", 10, 0, NULL, (const int[]){QUEUE_OUTPUT_JL_H, -1}},
    [QUEUE_UI_NJOBS] = {"NJOBS", NULL, "NJOBS", 10, 0, NULL, (const int[]){QUEUE_OUTPUT_NJOBS, -1}},
    [QUEUE_UI_PEND] = {"PEND", NULL, "PEND", 10, 0, NULL, (const int[]){QUEUE_OUTPUT_PEND, -1}},
    [QUEUE_UI_RUN] = {"RUN", NULL, "RUN", 10, 0, NULL, (const int[]){QUEUE_OUTPUT_RUN, -1}},
    [QUEUE_UI_SUSP] = {"SUSP", NULL, "SUSP", 10, 0, NULL, (const int[]){QUEUE_OUTPUT_SSUSP, QUEUE_OUTPUT_USUSP, -1}},
    [QUEUE_UI_RSV] = {"RSV", NULL, "RSV", 10, 0, NULL, (const int[]){QUEUE_OUTPUT_RSV, -1}},
    [QUEUE_UI_USUSP] = {"USUSP", NULL, "USUSP", 10, 0, NULL, (const int[]){QUEUE_OUTPUT_USUSP, -1}},
    [QUEUE_UI_SSUSP] = {"SSUSP", NULL, "SSUSP", 10, 0, NULL, (const int[]){QUEUE_OUTPUT_SSUSP, -1}},
    [QUEUE_UI_NICE] = {"NICE", NULL, "NICE", 6, 0, NULL, (const int[]){QUEUE_OUTPUT_NICE, -1}},
    [QUEUE_UI_HOSTS] = {"HOSTS", NULL, "HOSTS", 50, 0, NULL, (const int[]){QUEUE_OUTPUT_HOSTS, -1}},
    [QUEUE_UI_RES_REQ] = {"RES_REQ", NULL, "RES_REQ", 20, 0, NULL, (const int[]){QUEUE_OUTPUT_RES_REQ, -1}},
    [QUEUE_UI_MAX_CORELIMIT] = {"MAX_CORELIMIT", "CORELIMIT", "MAX_CORELIMIT", 8, 0, NULL, (const int[]){QUEUE_OUTPUT_MAX_CORELIMIT, -1}},
    [QUEUE_UI_MAX_CPULIMIT] = {"MAX_CPULIMIT", "CPULIMIT", "MAX_CPULIMIT", 30, 0, NULL, (const int[]){QUEUE_OUTPUT_MAX_CPULIMIT, -1}},
    [QUEUE_UI_DEFAULT_CPULIMIT] = {"DEFAULT_CPULIMIT", "DEF_CPULIMIT", "DEFAULT_CPULIMIT", 30, 0, NULL, (const int[]){QUEUE_OUTPUT_DEFAULT_CPULIMIT, -1}},
    [QUEUE_UI_MAX_DATALIMIT] = {"MAX_DATALIMIT", "DATALIMIT", "MAX_DATALIMIT", 8, 0, NULL, (const int[]){QUEUE_OUTPUT_MAX_DATALIMIT, -1}},
    [QUEUE_UI_DEFAULT_DATALIMIT] = {"DEFAULT_DATALIMIT", "DEF_DATALIMIT", "DEFAULT_DATALIMIT", 8, 0, NULL, (const int[]){QUEUE_OUTPUT_DEFAULT_DATALIMIT, -1}},
    [QUEUE_UI_MAX_FILELIMIT] = {"MAX_FILELIMIT", "FILELIMIT", "MAX_FILELIMIT", 8, 0, NULL, (const int[]){QUEUE_OUTPUT_MAX_FILELIMIT, -1}},
    [QUEUE_UI_MAX_MEMLIMIT] = {"MAX_MEMLIMIT", "MEMLIMIT", "MAX_MEMLIMIT", 8, 0, NULL, (const int[]){QUEUE_OUTPUT_MAX_MEMLIMIT, -1}},
    [QUEUE_UI_DEFAULT_MEMLIMIT] = {"DEFAULT_MEMLIMIT", "DEF_MEMLIMIT", "DEFAULT_MEMLIMIT", 8, 0, NULL, (const int[]){QUEUE_OUTPUT_DEFAULT_MEMLIMIT, -1}},
    [QUEUE_UI_MAX_PROCESSLIMIT] = {"MAX_PROCESSLIMIT", "PROCESSLIMIT", "MAX_PROCESSLIMIT", 8, 0, NULL, (const int[]){QUEUE_OUTPUT_MAX_PROCESSLIMIT, -1}},
    [QUEUE_UI_DEFAULT_PROCESSLIMIT] = {"DEFAULT_PROCESSLIMIT", "DEF_PROCESSLIMIT", "DEFAULT_PROCESSLIMIT", 8, 0, NULL, (const int[]){QUEUE_OUTPUT_DEFAULT_PROCESSLIMIT, -1}},
    [QUEUE_UI_MAX_STACKLIMIT] = {"MAX_STACKLIMIT", "STACKLIMIT", "MAX_STACKLIMIT", 8, 0, NULL, (const int[]){QUEUE_OUTPUT_MAX_STACKLIMIT, -1}},
    [QUEUE_UI_MAX_SWAPLIMIT] = {"MAX_SWAPLIMIT", "SWAPLIMIT", "MAX_SWAPLIMIT", 8, 0, NULL, (const int[]){QUEUE_OUTPUT_MAX_SWAPLIMIT, -1}},
    [QUEUE_UI_MAX_TASKLIMIT] = {"MAX_TASKLIMIT", "TASKLIMIT", "MAX_TASKLIMIT", 6, 0, NULL, (const int[]){QUEUE_OUTPUT_MAX_TASKLIMIT, -1}},
    [QUEUE_UI_MIN_TASKLIMIT] = {"MIN_TASKLIMIT", NULL, "MIN_TASKLIMIT", 6, 0, NULL, (const int[]){QUEUE_OUTPUT_MIN_TASKLIMIT, -1}},
    [QUEUE_UI_DEFAULT_TASKLIMIT] = {"DEFAULT_TASKLIMIT", "DEF_TASKLIMIT", "DEFAULT_TASKLIMIT", 6, 0, NULL, (const int[]){QUEUE_OUTPUT_DEFAULT_TASKLIMIT, -1}}};

const struct fmt_field_def output_lim_fields[OUTPUT_LIM_FIELDS_COUNT] = {
    [LIM_UI_HOST_NAME] = {"HOST_NAME", "HNAME", "HOST_NAME", 20, 0, NULL, (const int[]){LIM_OUTPUT_HOST_NAME, -1}},
    [LIM_UI_TYPE] = {"TYPE", NULL, "type", 10, 0, NULL, (const int[]){LIM_OUTPUT_TYPE, -1}},
    [LIM_UI_MODEL] = {"MODEL", NULL, "model", 10, 0, NULL, (const int[]){LIM_OUTPUT_MODEL, -1}},
    [LIM_UI_CPUF] = {"CPUF", NULL, "cpuf", 10, 0, NULL, (const int[]){LIM_OUTPUT_MODEL, -1}},
    [LIM_UI_NCPUS] = {"NCPUS", NULL, "ncpus", 8, 0, NULL, (const int[]){LIM_OUTPUT_MAX_CPUS, -1}},
    [LIM_UI_MAXMEM] = {"MAXMEM", NULL, "maxmem", 10, 0, NULL, (const int[]){LIM_OUTPUT_MAX_MEM, -1}},
    [LIM_UI_MAXSWP] = {"MAXSWP", NULL, "maxswp", 10, 0, NULL, (const int[]){LIM_OUTPUT_MAX_SWAP, -1}},
    [LIM_UI_SERVER] = {"SERVER", NULL, "server", 10, 0, NULL, (const int[]){LIM_OUTPUT_SERVER, -1}},
    [LIM_UI_RESOURCES] = {"RESOURCES", "RES", "RESOURCES", 20, 0, NULL, (const int[]){LIM_OUTPUT_RESOURCES, -1}},
    [LIM_UI_MAXTMP] = {"MAXTMP", NULL, "maxtmp", 10, 0, NULL, (const int[]){LIM_OUTPUT_MAX_TMP, -1}},
    [LIM_UI_NPROCS] = {"NPROCS", NULL, "nprocs", 8, 0, NULL, (const int[]){LIM_OUTPUT_MAX_CPUS, -1}},
    [LIM_UI_RUN_WINDOWS] = {"RUN_WINDOWS", "RUNWIN", "RUN_WINDOWS", 20, 0, NULL, (const int[]){LIM_OUTPUT_SERVER, LIM_OUTPUT_WINDOWS, -1}}};

static int
fmt_fields_requested(const char *fields, const char *name)
{
    const char *p;
    size_t nameLen;

    if (!fields || fields[0] == '\0' || !name)
        return 0;

    nameLen = strlen(name);
    p = fields;
    while (*p) {
        const char *start;
        size_t len;

        while (*p && isspace((unsigned char)*p))
            p++;
        start = p;
        while (*p && !isspace((unsigned char)*p))
            p++;
        len = (size_t)(p - start);
        if (len == nameLen && strncasecmp(start, name, nameLen) == 0)
            return 1;
    }

    return 0;
}

void
fmt_named_schema(const char *fields, const struct fmt_field_def *defs, int count,
                 struct output_schema *schema)
{
    int i;
    memset(schema, 0, sizeof(*schema));
    if (!fields || !*fields)
        return;
    for (i = 0; i < count; i++)
        if (fmt_fields_requested(fields, defs[i].name) ||
            (defs[i].alias && fmt_fields_requested(fields, defs[i].alias)))
            fmt_add_dependencies(schema, &defs[i]);
    if (defs == output_job_fields && fmt_fields_requested(fields, "HOST_SPEC"))
        output_add(schema, JOB_OUTPUT_HOST_SPEC);
}
