/*
 * Copyright (C) 2021-2025 Bytedance Ltd. and/or its affiliates
 *
 * $Id: lshosts.c 397 2007-11-26 19:04:00Z mblack $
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

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <malloc.h>
#include <sys/types.h>
#include <netdb.h>
#include "../lsf.h"

#include "../lib/lproto.h"
#include "../intlib/intlibout.h"
#include "../intlib/outfields.h"
#include "../intlib/outputopts.h"

static int jsonflag = 0;

#include <math.h>

#define NL_SETN 27


static void usage(char *);
static void print_long(struct hostInfo *hostInfo);
static void print_o(struct hostInfo *hostInfo, int numHosts,
                    const struct fmt_request *request, int noheader);
static char *stripSpaces(char *);


struct indexFmt {
    char *name;
    char *hdr;
    char *busy;
    char *ok;
    float scale;
};


struct indexFmt fmt1[] = {
{ "r15s", "%6s",  "*%4.1f",   "%5.1f",      1.0 },
{ "r1m",  "%6s",  "*%4.1f",   "%5.1f",      1.0 },
{ "r15m", "%6s",  "*%4.1f",   "%5.1f",      1.0 },
{ "ut",   "%5s", "*%3.0f%%", "%3.0f%%",  100.0},
{ "pg",   "%6s", "*%4.1f",   "%4.1f",     1.0},
{ "io",   "%6s", "*%4.0f",   "%4.0f",     1.0},
{ "ls",   "%5s", "*%2.0f",   "%2.0f",     1.0},
{ "it",   "%5s", "*%3.0f",   "%4.0f" ,     1.0},
{ "tmp",  "%6s", "*%4.0fM",  "%4.0fM",     1.0},
{ "swp",  "%6s", "*%3.0fM",  "%4.0fM",     1.0},
{ "mem",  "%6s", "*%3.0fM",  "%4.0fM",     1.0},
{ "dflt", "%7s", "*%6.1f"  , "%6.1f",      1.0 },
{  NULL,  "%7s", "*%6.1f"  , " %6.1f",      1.0 }
}, *fmt;

#define host_output_fields output_lim_fields

#define NUM_HOST_OUTPUT_FIELDS \
    ((int)(sizeof(host_output_fields) / sizeof(host_output_fields[0])))

static char *
stripSpaces(char *field)
{
    char *cp;
    int len, i;

    cp = field;
    while (*cp == ' ')
        cp++;

    len = strlen(field);
    i = len - 1;
    while((i > 0) && (field[i] == ' '))
        i--;
    if (i < len-1)
        field[i] = '\0';
    return(cp);
}

static void
usage(char *cmd)
{
    fprintf(stderr, "%s: %s [-h] [-V] "
            "[-l | [[-w | -o output_format [-json]] [-noheader]]] "
            "[-R res_req] [host_name ...]\n", I18N_Usage, cmd);
    fprintf(stderr, "%s\n %s [-h] [-V] -s [static_resouce_name ...]\n", I18N_or, cmd);
}

static void
print_long(struct hostInfo *hostInfo)
{
    int i;
    float *li;
    char  *sp;
    static char first = TRUE;
    static char line[132];
    int newIndexLen, retVal;
    static char **indxnames;
    char **shareNames, **shareValues, **formats;
    char strbuf1[30],strbuf2[30],strbuf3[30];


    if (first) {
        char tmpbuf[MAXLSFNAMELEN];
        int  fmtid;


        if(!(fmt=(struct indexFmt *)
            malloc((hostInfo->numIndx+2)*sizeof (struct indexFmt)))) {
            lserrno=LSE_MALLOC;
            ls_perror("print_long");
            exit(-1);
        }
        for (i=0; i<NBUILTINDEX+2; i++)
            fmt[i]=fmt1[i];

        TIMEIT(0, (indxnames = ls_indexnames(NULL)), "ls_indexnames");
        if (indxnames == NULL) {
            ls_perror("ls_indexnames");
            exit(-1);
        }
        for(i=0; indxnames[i]; i++) {
            if (i > MEM)
                fmtid = MEM + 1;
            else
                fmtid = i;

            if ((fmtid == MEM +1) && (newIndexLen = strlen(indxnames[i])) >= 7) {
		snprintf(tmpbuf, sizeof(tmpbuf), "%*s", newIndexLen + 1,
                         indxnames[i]);
	    }
            else
                sprintf(tmpbuf, fmt[fmtid].hdr, indxnames[i]);
            strcat(line, tmpbuf);
        }
        first = FALSE;
    }

    printf("\n%s:  %s\n",
	_i18n_msg_get(ls_catd,NL_SETN, 1601, "HOST_NAME"), /* catgets 1601 */
	hostInfo->hostName);
    {
        char *buf1, *buf2, *buf3, *buf4, *buf5, *buf6, *buf7, *buf8, *buf9, *buf10;

	buf1 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1602, "type")); /* catgets 1602 */
	buf2 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1603, "model")); /* catgets 1603 */
	buf3 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1604, "cpuf")); /* catgets 1604 */
	buf4 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1605, "ncpus")); /* catgets 1605 */
	buf5 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1606, "ndisks")); /* catgets 1606 */
	buf6 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1607, "maxmem")); /* catgets 1607 */
	buf7 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1608, "maxswp")); /* catgets 1608 */
	buf8 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1609, "maxtmp")); /* catgets 1609 */
	buf9 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1610, "rexpri")); /* catgets 1610 */
	buf10= putstr_(_i18n_msg_get(ls_catd,NL_SETN,1611, "server")); /* catgets 1611 */

    	printf("%-10.10s %11.11s %5.5s %5.5s %6.6s %6.6s %6.6s %6.6s %6.6s %6.6s\n",
	       buf1, buf2, buf3, buf4, buf5, buf6, buf7, buf8, buf9, buf10);

	FREEUP(buf1);
	FREEUP(buf2);
	FREEUP(buf3);
	FREEUP(buf4);
	FREEUP(buf5);
	FREEUP(buf6);
	FREEUP(buf7);
	FREEUP(buf8);
	FREEUP(buf9);
	FREEUP(buf10);

    }
    if (hostInfo->isServer) {
	sprintf(strbuf1,"%-10s",hostInfo->hostType);strbuf1[10]='\0';
	sprintf(strbuf2,"%11s",hostInfo->hostModel);strbuf2[11]='\0';
	sprintf(strbuf3,"%5.1f",hostInfo->cpuFactor);strbuf3[5]='\0';
	printf("%-10s %11s %5s ",strbuf1,strbuf2,strbuf3);
        if (hostInfo->maxCpus > 0)
            printf("%5d %6d %5dM %5dM %5dM %6d %6s\n",
                hostInfo->maxCpus, hostInfo->nDisks, hostInfo->maxMem,
                hostInfo->maxSwap, hostInfo->maxTmp,
                hostInfo->rexPriority, I18N_Yes);
        else
            printf("%5s %6s %6s %6s %6s %6d %6s\n",
                "-", "-", "-", "-", "-", hostInfo->rexPriority,
		I18N_Yes); /* catgets 1612  */
    } else {
	sprintf(strbuf1,"%-10s",hostInfo->hostType);strbuf1[10]='\0';
	sprintf(strbuf2,"%11s",hostInfo->hostModel);strbuf2[11]='\0';
	sprintf(strbuf3,"%5.1f",hostInfo->cpuFactor);strbuf3[5]='\0';
	printf("%-10s %11s %5s ",strbuf1,strbuf2,strbuf3);
	printf("%5s %6s %6s %6s %6s %6s %6s\n",
                "-", "-", "-", "-", "-", "-",
	       I18N_No); /* catgets 1613 */
    }


    if (sharedResConfigured_ == TRUE) {
        if ((retVal = makeShareField(hostInfo->hostName, TRUE, &shareNames,
            &shareValues, &formats)) > 0) {


            for (i = 0; i < retVal; i++) {
                printf(formats[i], shareNames[i]);
            }
            printf("\n");
            for (i = 0; i < retVal; i++) {
                printf(formats[i], shareValues[i]);
            }

            printf("\n");
        }
    }

    printf("\n");
    printf("%s: ",
	_i18n_msg_get(ls_catd,NL_SETN,1614, "RESOURCES")); /* catgets 1614 */
    if (hostInfo->nRes) {
        int first = TRUE;
	for (i=0; i < hostInfo->nRes; i++) {
            if (! first)
               printf(" ");
            else
               printf("(");
	    printf("%s", hostInfo->resources[i]);
            first = FALSE;
        }
        printf(")\n");
    } else {
        printf("%s\n",
	    _i18n_msg_get(ls_catd,NL_SETN,1615, "Not defined")); /* catgets 1615 */
    }

    printf("%s: ",
	_i18n_msg_get(ls_catd,NL_SETN,1616, "RUN_WINDOWS")); /* catgets 1616  */
    if (hostInfo->isServer) {
	if (strcmp(hostInfo->windows, "-") == 0)
	    fputs(
		_i18n_msg_get(ls_catd,NL_SETN,1617, " (always open)\n"), /* catgets 1617 */
		stdout);
	else
	    printf("%s\n", hostInfo->windows);
    } else {
	printf(_i18n_msg_get(ls_catd,NL_SETN,1618, "Not applicable for client-only host\n")); /* catgets 1618 */
    }

    if (! hostInfo->isServer) {
        printf("\n");
	return;
    }


    printf("\n");
    printf(_i18n_msg_get(ls_catd,NL_SETN,1626, "LOAD_THRESHOLDS:")); /* catgets 1626 */
    printf("\n%s\n",line);
    li = hostInfo->busyThreshold;
    for(i=0; indxnames[i]; i++) {
        char tmpfield[MAXLSFNAMELEN];
        int id;

        if (i > MEM)
            id = MEM + 1;
        else
            id = i;
        if (fabs(li[i]) >= (double) INFINIT_LOAD)
            sp = "-";
        else {
            sprintf(tmpfield, fmt[id].ok,  li[i] * fmt[id].scale);
            sp = stripSpaces(tmpfield);
        }
	if ((id == MEM + 1) && (newIndexLen = strlen (indxnames[i])) >= 7 ){
            printf("%*s", newIndexLen + 1, sp);
        }
	else
            printf(fmt[id].hdr, sp);
    }

    printf("\n");
}

static unitTypes
get_unit_for_limits(void)
{
    return unitForLimits;
}

static const char *
get_unit_suffix(unitTypes unit)
{
    switch (unit) {
    case Gigabytes:
        return "G";
    case Terabytes:
        return "T";
    case Petabytes:
        return "P";
    case Exabytes:
        return "E";
    case Megabytes:
    default:
        return "M";
    }
}

static double
get_unit_scale(unitTypes unit)
{
    double scale = 1.0;
    int i;

    for (i = 0; i < (int)unit; i++)
        scale *= 1024.0;

    return scale;
}

static void
format_space(int value, unitTypes unit, char *buf, size_t buflen)
{
    double scaled;

    if (value <= 0) {
        snprintf(buf, buflen, "-");
        return;
    }

    scaled = (double)value / get_unit_scale(unit);
    snprintf(buf, buflen, "%g%s", scaled, get_unit_suffix(unit));
}

static void
format_int(int value, char *buf, size_t buflen)
{
    if (value > 0)
        snprintf(buf, buflen, "%d", value);
    else
        snprintf(buf, buflen, "-");
}

static char *
make_resource_string(struct hostInfo *hostInfo)
{
    int i;
    size_t needed = 3;
    size_t used = 0;
    char *value;

    if (hostInfo->nRes <= 0 || !hostInfo->resources)
        return strdup("-");

    for (i = 0; i < hostInfo->nRes; i++) {
        const char *resource = hostInfo->resources[i];
        size_t length;

        if (!resource || resource[0] == '\0')
            resource = "-";
        length = strlen(resource);
        if (length > (size_t)-1 - needed - (i > 0 ? 1 : 0))
            return NULL;
        needed += length + (i > 0 ? 1 : 0);
    }

    value = malloc(needed);
    if (!value)
        return NULL;

    value[used++] = '(';
    for (i = 0; i < hostInfo->nRes; i++) {
        const char *resource = hostInfo->resources[i];
        size_t length;

        if (!resource || resource[0] == '\0')
            resource = "-";
        length = strlen(resource);
        if (i > 0)
            value[used++] = ' ';
        memcpy(value + used, resource, length);
        used += length;
    }
    value[used++] = ')';
    value[used] = '\0';
    return value;
}


static const char *
lim_host_name(struct hostInfo *hostInfo, unitTypes unit, const char *resources, char *buf, size_t buflen)
{
    return hostInfo->hostName[0] ? hostInfo->hostName : "-";
}

static const char *
lim_type(struct hostInfo *hostInfo, unitTypes unit, const char *resources, char *buf, size_t buflen)
{
    return hostInfo->hostType && hostInfo->hostType[0]
           ? hostInfo->hostType : "-";
}

static const char *
lim_model(struct hostInfo *hostInfo, unitTypes unit, const char *resources, char *buf, size_t buflen)
{
    return hostInfo->hostModel && hostInfo->hostModel[0]
           ? hostInfo->hostModel : "-";
}

static const char *
lim_cpuf(struct hostInfo *hostInfo, unitTypes unit, const char *resources, char *buf, size_t buflen)
{
    snprintf(buf, buflen, "%.1f", hostInfo->cpuFactor);
    return buf;
}

static const char *
lim_ncpus(struct hostInfo *hostInfo, unitTypes unit, const char *resources, char *buf, size_t buflen)
{
    format_int(hostInfo->maxCpus, buf, buflen);
    return buf;
}

static const char *
lim_maxmem(struct hostInfo *hostInfo, unitTypes unit, const char *resources, char *buf, size_t buflen)
{
    format_space(hostInfo->maxMem, unit, buf, buflen);
    return buf;
}

static const char *
lim_maxswp(struct hostInfo *hostInfo, unitTypes unit, const char *resources, char *buf, size_t buflen)
{
    format_space(hostInfo->maxSwap, unit, buf, buflen);
    return buf;
}

static const char *
lim_server(struct hostInfo *hostInfo, unitTypes unit, const char *resources, char *buf, size_t buflen)
{
    snprintf(buf, buflen, "%s", hostInfo->isServer ? I18N_Yes : I18N_No);
    return buf;
}

static const char *
lim_resources(struct hostInfo *hostInfo, unitTypes unit, const char *resources, char *buf, size_t buflen)
{
    return resources;
}

static const char *
lim_maxtmp(struct hostInfo *hostInfo, unitTypes unit, const char *resources, char *buf, size_t buflen)
{
    format_space(hostInfo->maxTmp, unit, buf, buflen);
    return buf;
}

static const char *
lim_nprocs(struct hostInfo *hostInfo, unitTypes unit, const char *resources, char *buf, size_t buflen)
{
    format_int(hostInfo->maxCpus, buf, buflen);
    return buf;
}

static const char *
lim_run_windows(struct hostInfo *hostInfo, unitTypes unit, const char *resources, char *buf, size_t buflen)
{
    if (hostInfo->isServer)
        return hostInfo->windows && hostInfo->windows[0] &&
               strcmp(hostInfo->windows, "-") != 0
               ? hostInfo->windows : "always open";
    else
        snprintf(buf, buflen, "-");
    return buf;
}

static const char *(*const lim_getters[OUTPUT_LIM_FIELDS_COUNT])(struct hostInfo *hostInfo, unitTypes unit, const char *resources, char *buf, size_t buflen) = {
    [LIM_UI_HOST_NAME] = lim_host_name,
    [LIM_UI_TYPE] = lim_type,
    [LIM_UI_MODEL] = lim_model,
    [LIM_UI_CPUF] = lim_cpuf,
    [LIM_UI_NCPUS] = lim_ncpus,
    [LIM_UI_MAXMEM] = lim_maxmem,
    [LIM_UI_MAXSWP] = lim_maxswp,
    [LIM_UI_SERVER] = lim_server,
    [LIM_UI_RESOURCES] = lim_resources,
    [LIM_UI_MAXTMP] = lim_maxtmp,
    [LIM_UI_NPROCS] = lim_nprocs,
    [LIM_UI_RUN_WINDOWS] = lim_run_windows,
};

static void
print_o(struct hostInfo *hostInfo, int numHosts,
        const struct fmt_request *request, int noheader)
{
    cJSON *records = jsonflag ? cJSON_CreateArray() : NULL;
    cJSON *record = NULL;
    char value[MAXLINELEN];
    unitTypes unit;
    int needResources, i, j;

    unit = get_unit_for_limits();
    needResources = request->selected[LIM_UI_RESOURCES];
    if (jsonflag && !records) exit(-1);
    if (!jsonflag && !noheader)
        fmt_output_print_header(stdout, request);
    for (i = 0; i < numHosts; i++) {
        char *resources = NULL;

        if (needResources)
            resources = make_resource_string(&hostInfo[i]);
        if (needResources && !resources) {
            lserrno = LSE_MALLOC;
            ls_perror("make_resource_string");
            exit(-1);
        }
        if (jsonflag) {
            record = cJSON_CreateObject();
            if (!record) { cJSON_Delete(records); exit(-1); }
            cJSON_AddItemToArray(records, record);
        }
        for (j = 0; j < request->num_columns; j++) {
            const char *fieldValue;

            fieldValue = lim_getters[request->columns[j].ui_index](&hostInfo[i], unit, resources ? resources : "-", value, sizeof(value));
            if (jsonflag) {
                if (fmt_json_value(record, request, j, fieldValue) < 0) {
                    cJSON_Delete(records);
                    exit(-1);
                }
            } else fmt_output_print_value(stdout, request, j, fieldValue);
        }
        if (!jsonflag) fmt_output_print_eol(stdout);
        free(resources);
    }

    if (jsonflag && fmt_json_print(stdout, "lshosts", "HOSTS", records) < 0)
        exit(-1);
}

int
main(int argc, char **argv)
{
    static char fname[] = "lshosts/main";
    char   **namebufs = NULL;
    struct hostInfo *hostinfo;
    int    numhosts = 0;
    struct hostent *hp;
    int    i, j;
    char   *resReq = NULL;
    char   *fieldName = NULL;
    char   longformat = FALSE;
    char   longname = FALSE;
    char   oflag = FALSE;
    int    noheader = FALSE;
    char   staticResource = FALSE, otherOption = FALSE;
    int extView = FALSE;
    int achar;
    int     unknown;
    int     options=0;
    int isClus;
    struct fmt_request formatRequest = {0};
    char fmtErrbuf[MAXLINELEN];
    const struct output_schema *schema = NULL;


    _i18n_init ( I18N_CAT_MIN );

    if (ls_initdebug(argv[0]) < 0) {
        ls_perror("ls_initdebug");
        exit(-1);
    }
    if (logclass & (LC_TRACE))
        ls_syslog(LOG_DEBUG, "%s: Entering this routine...", fname);

    while ((achar = getopt_output(argc, argv, "hVseR:lwo:j:")) != EOF) {
        switch (achar) {
            case 'h':
                usage(argv[0]);
                exit(0);
            case 'V':
                fputs(_LS_VERSION_, stdout);
                exit(0);
            case OPT_NOHEADER:
                noheader = TRUE;
                break;
            case 's':
                staticResource = TRUE;
                continue;
            case 'e':
                if (!staticResource) {
                    usage(argv[0]);
                    exit(-1);
                }
                extView = TRUE;
                continue;
            case 'j':
                if (strcmp(optarg, "son") != 0) {
                    usage(argv[0]);
                    exit(-1);
                }
                jsonflag = 1;
                break;
            case 'R':
                if (strlen(optarg) > MAXLINELEN) {
                    printf(" %s", I18N(1645, "The resource requirement string exceeds the maximum length of 512 characters. Specify a shorter resource requirement.\n")); /* catgets  1645  */
                    exit (-1);
                }
                resReq = optarg;
                break;
            case 'l':
                if (longname || oflag) {
                    usage(argv[0]);
                    exit(-1);
                }
                longformat = TRUE;
                break;
            case 'w':
                if (longformat || oflag) {
                    usage(argv[0]);
                    exit(-1);
                }
                longname = TRUE;
                break;
            case 'o':
                if (longformat || longname || oflag || *optarg == '\0') {
                    usage(argv[0]);
                    exit(-1);
                }
                oflag = TRUE;
                fieldName = optarg;
                break;
            default:
                usage(argv[0]);
                exit(-1);
        }
        otherOption = TRUE;
    }
    if ((staticResource && otherOption) || (longformat && noheader)) {
        usage(argv[0]);
        exit(-1);
    }
    if (staticResource) {
        displayShareResource(argc, argv, optind, TRUE, extView);
    } else {
        namebufs = calloc((size_t)argc + 1, sizeof(char *));
        if (!namebufs) {
            lserrno = LSE_MALLOC;
            ls_perror("calloc");
            exit(-1);
        }
        if (jsonflag && !oflag) {
            fprintf(stderr, "lshosts: -json requires -o.\n");
            exit(-1);
        }
        if (oflag) {
            if (fmt_output_parse(fieldName, host_output_fields,
                                 NUM_HOST_OUTPUT_FIELDS,
                                 &formatRequest, fmtErrbuf,
                                 sizeof(fmtErrbuf)) < 0) {
                fprintf(stderr, "%s\n", fmtErrbuf);
                exit(-1);
            }
            schema = &formatRequest.schema;
        }

	        i=0;
        unknown = 0;
        for ( ; optind < argc ; optind++) {
    	    if (strcmp(argv[optind],"allclusters") == 0) {
	        options = ALL_CLUSTERS;
	        i = 0;
                break;
            }
            if ( (isClus = ls_isclustername(argv[optind])) < 0 ) {
	        fprintf(stderr, "lshosts: %s\n", ls_sysmsg());
                unknown = 1;
                continue;
            } else if ((isClus == 0) &&
                       ((hp = Gethostbyname_(argv[optind])) == NULL)) {
                fprintf(stderr, "\
%s: gethostbyname() failed for host %s.\n", __func__, argv[optind]);
                unknown = 1;
                continue;
            }
            namebufs[i] = strdup(isClus ? argv[optind] : hp->h_name);
            if (namebufs[i] == NULL) {
                if (oflag)
                    fmt_output_free(&formatRequest);
                perror("strdup()");
                exit(-1);
            }
            i++;
        }

        if (i == 0 && unknown == 1) {
            if (oflag)
                fmt_output_free(&formatRequest);
            exit(-1);
        }

        if (i == 0) {
            TIMEIT(0, (hostinfo = ls_gethostinfo_indexed(resReq, &numhosts,
                                                        NULL, 0, options,
                                                        schema)),
                   "ls_gethostinfo_indexed");
            if (hostinfo == NULL) {
                if (oflag && lserrno == LSE_PROTOC_LIM) {
                    fprintf(stderr, "Server version does not support custom output.\n");
                    exit(-1);
                }
                if (oflag)
                    fmt_output_free(&formatRequest);
                ls_perror("ls_gethostinfo()");
                exit(-1);
            }
        } else {
	    TIMEIT(0, (hostinfo = ls_gethostinfo_indexed(resReq, &numhosts,
                                                        namebufs, i, 0,
                                                        schema)),
                   "ls_gethostinfo_indexed");
	    if (hostinfo == NULL) {
	        if (oflag && lserrno == LSE_PROTOC_LIM) {
	            fprintf(stderr, "Server version does not support custom output.\n");
	            exit(-1);
	        }
	        if (oflag)
	            fmt_output_free(&formatRequest);
	        ls_perror("ls_gethostinfo");
	        exit(-1);
	    }
        }

        for (j = 0; j < i; j++)
            free(namebufs[j]);
        free(namebufs);
        namebufs = NULL;

        if (oflag) {
            print_o(hostinfo, numhosts, &formatRequest, noheader);
            fmt_output_free(&formatRequest);
            _i18n_end ( ls_catd );
            exit(0);
        } else if (!noheader && !longformat && !longname) {
	    char *buf1, *buf2, *buf3, *buf4, *buf5;
	    char *buf6, *buf7, *buf8, *buf9;

	    buf1 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1628, "HOST_NAME")); /* catgets 1628 */
	    buf2 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1602, "type")); /* catgets  1602  */
	    buf3 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1603, "model")); /* catgets  1603  */
	    buf4 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1604, "cpuf")); /* catgets  1604 */
	    buf5 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1605, "ncpus")); /* catgets  1605  */
	    buf6 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1607, "maxmem")); /* catgets  1607  */
	    buf7 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1608, "maxswp")); /* catgets  1608  */
	    buf8 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1611, "server")); /* catgets  1611  */
	    buf9 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1614, "RESOURCES")); /* catgets  1614  */

            printf("%-11.11s %7.7s %8.8s %5.5s %5.5s %6.6s %6.6s %6.6s %9.9s\n",
		buf1, buf2, buf3, buf4, buf5, buf6, buf7, buf8, buf9);

	    FREEUP(buf1);
	    FREEUP(buf2);
	    FREEUP(buf3);
	    FREEUP(buf4);
	    FREEUP(buf5);
	    FREEUP(buf6);
	    FREEUP(buf7);
	    FREEUP(buf8);
	    FREEUP(buf9);

        } else if (!noheader && longname) {
	    char *buf1, *buf2, *buf3, *buf4, *buf5;
	    char *buf6, *buf7, *buf8, *buf9;

	    buf1 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1628, "HOST_NAME")); /* catgets  1628 */
	    buf2 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1602, "type")); /* catgets  1602  */
	    buf3 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1603, "model")); /* catgets  1603  */
	    buf4 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1604, "cpuf")); /* catgets  1604  */
	    buf5 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1605, "ncpus")); /* catgets  1605  */
	    buf6 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1607, "maxmem")); /* catgets  1607  */
	    buf7 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1608, "maxswp")); /* catgets  1608  */
	    buf8 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1611, "server")); /* catgets  1611  */
	    buf9 = putstr_(_i18n_msg_get(ls_catd,NL_SETN,1614, "RESOURCES")); /* catgets  1614  */

            printf("%-25.25s %10.10s %11.11s %5.5s %5.5s %6.6s %6.6s %6.6s %9.9s\n",
		buf1, buf2, buf3, buf4, buf5, buf6, buf7, buf8, buf9);

	    FREEUP(buf1);
	    FREEUP(buf2);
	    FREEUP(buf3);
	    FREEUP(buf4);
	    FREEUP(buf5);
	    FREEUP(buf6);
	    FREEUP(buf7);
	    FREEUP(buf8);
	    FREEUP(buf9);
        }

        for (i=0;i<numhosts;i++) {
            char *server;
            int first;

            if (longformat) {
                print_long(&hostinfo[i]);
                continue;
            }

            if (hostinfo[i].isServer)
                server = I18N_Yes;
            else
                server = I18N_No;


    	    if(longname)
	        printf("%-25s %10s %11s %5.1f ", hostinfo[i].hostName,
	               hostinfo[i].hostType, hostinfo[i].hostModel,
                       hostinfo[i].cpuFactor);
            else
	        printf("%-11.11s %7.7s %8.8s %5.1f ", hostinfo[i].hostName,
	               hostinfo[i].hostType, hostinfo[i].hostModel,
                       hostinfo[i].cpuFactor);

	    if (hostinfo[i].maxCpus > 0)
	        printf("%5d",hostinfo[i].maxCpus);
	    else
                printf("%5.5s", "-");

	    if (hostinfo[i].maxMem > 0)
	        printf(" %5dM",hostinfo[i].maxMem);
	    else
	        printf(" %6.6s", "-");

            if (hostinfo[i].maxSwap > 0)
	        printf(" %5dM",hostinfo[i].maxSwap);
            else
	        printf(" %6.6s", "-");

            printf(" %6.6s", server);
            printf(" (");

            first = TRUE;
	    for (j=0; j<hostinfo[i].nRes; j++) {
                if (! first)
                   printf(" ");
	        printf("%s", hostinfo[i].resources[j]);
                first = FALSE;
            }

            fputs(")\n", stdout);
        }


        _i18n_end ( ls_catd );
        exit(0);
    }

    _i18n_end ( ls_catd );
    return(0);
}
