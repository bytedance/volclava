/*
 * Copyright (C) 2021-2026 Bytedance Ltd. and/or its affiliates
 *
 * $Id: mbd.serv.c 397 2007-11-26 19:04:00Z mblack $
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

#include "mbd.h"
#include "mbd.query.h"
#include "mbd.rsrclimit.h"
#include "../../lsf/intlib/outfields.h"

static unsigned int     msgcnt = 0;
extern int numLsbUsable;
extern char *env_dir;
extern int lsb_CheckMode;
extern int lsb_CheckError;
extern  sbdReplyType callSbdDebug(struct debugReq *pdebug);
extern int getXdrStrlen(char *);
extern  bool_t xdr_resourceInfoReply (XDR *, struct resourceInfoReply *,
                                      struct LSFHeader *);
extern bool_t xdr_resourceInfoReq(XDR *, struct resourceInfoReq *,
                                  struct LSFHeader *);
extern int freeShareAcctInfoEnt(struct shareAcctInfoEnt *);

extern char *jgrpNodeParentPath(struct jgTreeNode *);
static int packJgrpInfo(struct jgTreeNode *, int, char **, int, int);
int packJobInfo(struct jData *, int, char **, int, int, int, const char *);
static int packJobOutput(struct jData *, int, char **, int, const char *);
static int encodeJobOutput(struct jobOutputReply *, int, char **, int);
static void initSubmit(int *, struct submitReq *, struct submitMbdReply *);
static int sendBack(int, struct submitReq *, struct submitMbdReply *, int);
static int sendBackPack(int, int, int, struct submitMbdReply *, int, int, int);
static void addPendSigEvent(struct sbdNode *sbdPtr);
static void freeJobHead (struct jobInfoHead *);
static void freeJobInfoReply (struct jobInfoReply *);
static void freeShareResourceInfoReply (struct  lsbShareResourceInfoReply *);
static int ensureNodeListCapacity(struct nodeList **, int, int *);
static int selectQmbdSyncJobsByMode(int, struct jobInfoReq *,
                                    struct jData ***, struct jobMetaData ***,
                                    int *);
static int selectQmbdSyncJgrpsByMode(int, struct jobInfoReq *,
                                     struct nodeList **,
                                     struct jobMetaData ***, int *);
static int mergeQmbdSyncReply(int, int);
static void projectJobInfoReply(struct jobInfoReply *, const char *);
static void projectHostDataReply(struct hostDataReply *, const char *);
static void projectQueueInfoReply(struct queueInfoReply *, const char *);
extern void closeSession(int);

struct controlReq mbdCtrlReq;


static void
replaceOwnedString(char **value, char *replacement)
{
    FREEUP(*value);
    *value = safeSave(replacement ? replacement : "");
}

static void
projectHostDataReply(struct hostDataReply *reply, const char *fields)
{
    unsigned long long mask;
    int needsMemoryLoads;
    int i;

    if (!reply || !fields || fields[0] == '\0')
        return;

    mask = OUTPUT_MASK(fields, host);
    needsMemoryLoads = (mask & ((1ULL << 10) | (1ULL << 11) | (1ULL << 12))) != 0;
    if (!needsMemoryLoads)
        reply->nIdx = 0;

    for (i = 0; i < reply->numHosts; i++) {
        if (!(mask & (1ULL << 9)))
            reply->hosts[i].windows = "";
        reply->hosts[i].actionComment = "";
    }
}

static void
projectQueueInfoReply(struct queueInfoReply *reply, const char *fields)
{
    unsigned long long mask;
    int i;

    if (!reply || !fields || fields[0] == '\0')
        return;

    mask = OUTPUT_MASK(fields, queue);
    reply->nIdx = 0;
    for (i = 0; i < reply->numQueues; i++) {
        struct queueInfoEnt *queue = &reply->queues[i];

        if (!(mask & (1ULL << 1)))
            queue->description = "";
        if (!(mask & (1ULL << 16)))
            replaceOwnedString(&queue->hostList, "");
        if (!(mask & (1ULL << 17)))
            replaceOwnedString(&queue->resReq, "");

        replaceOwnedString(&queue->windows, "");
        replaceOwnedString(&queue->windowsD, "");
        replaceOwnedString(&queue->defaultHostSpec, "");
        replaceOwnedString(&queue->userList, "");
        replaceOwnedString(&queue->hostSpec, "");
        replaceOwnedString(&queue->admins, "");
        replaceOwnedString(&queue->preCmd, "");
        replaceOwnedString(&queue->postCmd, "");
        replaceOwnedString(&queue->prepostUsername, "");
        replaceOwnedString(&queue->requeueEValues, "");
        replaceOwnedString(&queue->resumeCond, "");
        replaceOwnedString(&queue->stopCond, "");
        replaceOwnedString(&queue->jobStarter, "");
        replaceOwnedString(&queue->suspendActCmd, "");
        replaceOwnedString(&queue->resumeActCmd, "");
        replaceOwnedString(&queue->terminateActCmd, "");
        replaceOwnedString(&queue->chkpntDir, "");
        if (queue->shareAcctTree) {
            freeShareAcctInfoEnt(queue->shareAcctTree);
            FREEUP(queue->shareAcctTree);
        }
        queue->userShares = "";
        queue->actionComment = "";
    }
}

static void
projectJobInfoReply(struct jobInfoReply *reply, const char *fields)
{
    struct submitReq *bill;
    unsigned int mask;
    int i;

    if (!reply || !fields || fields[0] == '\0')
        return;

    mask = (unsigned int)OUTPUT_MASK(fields, job);
    bill = reply->jobBill;
    reply->numReasons = 0;
    reply->nIdx = 0;

    /* USER and PROJ_NAME are required by client-side visibility filters. */
    if (!(mask & JOB_OUTPUT_STAT))
        reply->status = 0;
    if (!(mask & JOB_OUTPUT_EXEC_HOST)) {
        for (i = 0; i < reply->numToHosts; i++)
            FREEUP(reply->toHosts[i]);
        FREEUP(reply->toHosts);
        reply->numToHosts = 0;
    }
    if (!(mask & JOB_OUTPUT_START_TIME))
        reply->startTime = 0;
    if (!(mask & JOB_OUTPUT_FINISH_TIME))
        reply->endTime = 0;
    if (!(mask & JOB_OUTPUT_EXIT_CODE))
        reply->exitStatus = 0;
    if (!(mask & JOB_OUTPUT_CPU_USED)) {
        reply->cpuTime = 0;
        reply->runRusage.utime = 0;
        reply->runRusage.stime = 0;
    }
    if (!(mask & JOB_OUTPUT_MEM))
        reply->runRusage.mem = 0;
    if (!(mask & JOB_OUTPUT_SWAP))
        reply->runRusage.swap = 0;
    if (!(mask & JOB_OUTPUT_PIDS)) {
        reply->runRusage.npids = 0;
        reply->runRusage.npgids = 0;
    }

    if (!(mask & JOB_OUTPUT_QUEUE))
        replaceOwnedString(&bill->queue, "");
    if (!(mask & JOB_OUTPUT_FROM_HOST))
        replaceOwnedString(&bill->fromHost, "");
    if (!(mask & JOB_OUTPUT_JOB_NAME))
        replaceOwnedString(&bill->jobName, "");
    if (!(mask & JOB_OUTPUT_SUBMIT_TIME))
        bill->submitTime = 0;
    replaceOwnedString(&bill->resReq, "");
    replaceOwnedString(&bill->dependCond, "");
    replaceOwnedString(&bill->command, "");
    replaceOwnedString(&bill->preExecCmd, "");
    replaceOwnedString(&bill->postExecCmd, "");
    replaceOwnedString(&bill->mailUser, "");
    replaceOwnedString(&bill->loginShell, "");
    replaceOwnedString(&bill->schedHostType, "");
    replaceOwnedString(&bill->jobDesc, "");
    replaceOwnedString(&bill->jobFile, "");
    replaceOwnedString(&bill->inFile, "");
    replaceOwnedString(&bill->outFile, "");
    replaceOwnedString(&bill->errFile, "");
    replaceOwnedString(&bill->inFileSpool, "");
    replaceOwnedString(&bill->commandSpool, "");
    replaceOwnedString(&bill->chkpntDir, "");
    replaceOwnedString(&bill->subHomeDir, "");
    replaceOwnedString(&bill->cwd, "");
    replaceOwnedString(&bill->hostSpec, "");
    if (bill->numAskedHosts > 0) {
        for (i = 0; i < bill->numAskedHosts; i++)
            FREEUP(bill->askedHosts[i]);
        FREEUP(bill->askedHosts);
        bill->numAskedHosts = 0;
    }
    FREEUP(bill->xf);
    bill->nxf = 0;

    reply->execHome = "";
    reply->execCwd = "";
    reply->execUsername = "";
    reply->parentGroup = "";
    reply->jName = "";
    reply->chargedSAAP = "";
    reply->mergedResReq = "";
    reply->effeResReq = "";
}

static int
ensureNodeListCapacity(struct nodeList **list, int numNodes, int *arraySize)
{
    struct nodeList *bigList;

    if (*arraySize == 0) {
        *arraySize = 32;
        *list = (struct nodeList *)calloc(*arraySize, sizeof(struct nodeList));
        if (*list == NULL)
            return LSBE_NO_MEM;
    } else if (numNodes >= *arraySize) {
        *arraySize *= 2;
        bigList = (struct nodeList *)realloc(*list,
                                             *arraySize * sizeof(struct nodeList));
        if (bigList == NULL) {
            FREEUP(*list);
            return LSBE_NO_MEM;
        }
        *list = bigList;
    }

    return LSBE_NO_ERROR;
}

static int
selectQmbdSyncJobsByMode(int syncMode, struct jobInfoReq *jobInfoReq,
                         struct jData ***syncJobList,
                         struct jobMetaData ***syncJobMetaList,
                         int *syncListSize)
{
    switch (syncMode) {
        case QMBD_JOB_SYNC_SHM:
            return selectQmbdShmSyncJobs(jobInfoReq, syncJobMetaList,
                                         syncListSize);
        case QMBD_JOB_SYNC_SOCKET:
            return selectQmbdSocketSyncJobs(jobInfoReq, syncJobList,
                                            syncListSize);
        case QMBD_JOB_SYNC_OFF:
        default:
            *syncListSize = 0;
            return LSBE_NO_JOB;
    }
}

static int
selectQmbdSyncJgrpsByMode(int syncMode, struct jobInfoReq *jobInfoReq,
                          struct nodeList **syncJgrplist,
                          struct jobMetaData ***syncJobMetaList,
                          int *syncListSize)
{
    switch (syncMode) {
        case QMBD_JOB_SYNC_SHM:
            return selectQmbdShmSyncJgrps(jobInfoReq, syncJobMetaList,
                                          syncListSize);
        case QMBD_JOB_SYNC_SOCKET:
            return selectQmbdSocketSyncJgrps(jobInfoReq, syncJgrplist,
                                             syncListSize);
        case QMBD_JOB_SYNC_OFF:
        default:
            *syncListSize = 0;
            return LSBE_NO_JOB;
    }
}

static int
mergeQmbdSyncReply(int reply, int syncReply)
{
    if ((reply == LSBE_NO_ERROR || reply == LSBE_NO_JOB)
        && syncReply == LSBE_NO_ERROR)
        return LSBE_NO_ERROR;
    if (reply == LSBE_NO_JOB && syncReply != LSBE_NO_JOB)
        return syncReply;
    return reply;
}

/*
 * Handle a badmin showconf mbd request
 * Build the MBD-visible showconf parameter list, encode it on the daemon
 * client channel, and return the daemon-side LSBE_* status in the reply header.
 * @param[in] chfd: Connected client channel
 * @param[in] reqHdr: Decoded request header
 * @return: 0 on success, -1 if encoding or channel write fails
 */
int
do_showConfReq(int chfd, struct LSFHeader *reqHdr)
{
    static char fname[] = "do_showConfReq";
    struct showConfReply reply;
    struct LSFHeader replyHdr;
    char *reply_buf;
    int bufSize;
    XDR xdrs2;
    int rc = LSBE_NO_ERROR;

    memset(&reply, 0, sizeof(reply));
    if (makeShowConfReply(SHOWCONF_MBD, &reply) < 0)
        rc = LSBE_NO_MEM;

    /* Error replies carry only an LSF header; success replies carry entries. */
    bufSize = (rc == LSBE_NO_ERROR) ? xdrShowConfReplySize(&reply)
                                    : LSF_HEADER_LEN;
    reply_buf = malloc(bufSize);
    if (reply_buf == NULL) {
        freeShowConfReply(&reply, TRUE);
        return -1;
    }

    initLSFHeader_(&replyHdr);
    replyHdr.opCode = rc;

    /* Keep the payload absent when the header already reports failure. */
    xdrmem_create(&xdrs2, reply_buf, bufSize, XDR_ENCODE);
    if (!xdr_encodeMsg(&xdrs2,
                       (rc == LSBE_NO_ERROR) ? (char *)&reply : NULL,
                       &replyHdr,
                       (rc == LSBE_NO_ERROR) ? xdr_showConfReply : NULL,
                       0,
                       NULL)) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_encodeMsg");
        xdr_destroy(&xdrs2);
        freeShowConfReply(&reply, TRUE);
        FREEUP(reply_buf);
        return -1;
    }

    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M, fname, "chanWrite_",
                  XDR_GETPOS(&xdrs2));
        xdr_destroy(&xdrs2);
        freeShowConfReply(&reply, TRUE);
        FREEUP(reply_buf);
        return -1;
    }

    xdr_destroy(&xdrs2);
    freeShowConfReply(&reply, TRUE);
    FREEUP(reply_buf);
    return 0;
}

int
do_submitReq(XDR *xdrs,
             int chfd,
             struct sockaddr_in *from,
             char *hostName,
             struct LSFHeader *reqHdr,
             struct sockaddr_in *laddr,
             struct lsfAuth *auth,
             int *schedule,
             int dispatch,
             struct jData **jobData)
{
    static char             fname[] = "do_submitReq";
    static struct submitMbdReply submitReply;
    static int              first = TRUE;
    static struct submitReq subReq;
    int                     reply;

    if (logclass & (LC_TRACE | LC_EXEC | LC_COMM))
        ls_syslog(LOG_DEBUG, "%s: Entering this routine...; host=%s, socket=%d", fname, hostName, chanSock_(chfd));


    initSubmit(&first, &subReq, &submitReply);


    if (!xdr_submitReq(xdrs, &subReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_submitReq");
        goto sendback;
    }


    if (!(subReq.options & SUB_RLIMIT_UNIT_IS_KB)) {
        convertRLimit(subReq.rLimits, 1);
    }

    reply = newJob (&subReq, &submitReply, chfd, auth, schedule, dispatch,
                    jobData);

    ls_syslog(LOG_DEBUG, "do_submitReq: receive job %d with postExecCmd=%s", submitReply.jobId, subReq.postExecCmd);

sendback:
    if (reply != 0 || submitReply.jobId <= 0 ) {
        if (logclass & (LC_TRACE | LC_EXEC )) {
            ls_syslog(LOG_DEBUG, "Job submission Failed due reason <%d> job <%d > JobName<%s> queue <%s> reqReq <%s> hostSpec <%s>  subHomeDir <%s> inFile <%s>  outFile <%s> errFile<%s> command <%s> inFileSpool <%s> commandSpool <%s> chkpntDir <%s> jobFile <%s> fromHost <%s>  cwd <%s> preExecCmd <%s> postExecCmd <%s>  mailUser <%s> projectName <%s> loginShell <%s> schedHostType <%s> numAskedHosts <%d> nxf <%d>  ",
                      reply,(nextJobId -1),
                      subReq.jobName,subReq.queue,
                      subReq.resReq,subReq.hostSpec,
                      subReq.subHomeDir,subReq.inFile,
                      subReq.outFile,subReq.errFile,
                      subReq.command,subReq.inFileSpool,
                      subReq.commandSpool,subReq.chkpntDir,
                      subReq.jobFile,subReq.fromHost,
                      subReq.cwd, subReq.preExecCmd, subReq.postExecCmd,
                      subReq.mailUser,subReq.projectName,
                      subReq.loginShell,subReq.schedHostType,
                      subReq.numAskedHosts,subReq.nxf);
        }
    }
    if (logclass & (LC_TRACE | LC_EXEC )) {
        ls_syslog(LOG_DEBUG, "Job submission before sendBack reply <%d> job <%d > JobName <%s> queue <%s> reqReq <%s> hostSpec <%s> subHomeDir <%s> inFile <%s>  outFile <%s> errFile<%s> command <%s> inFileSpool <%s> commandSpool <%s> chkpntDir <%s>  jobFile <%s> fromHost <%s>  cwd <%s> preExecCmd <%s> postExecCmd <%s> mailUser <%s> projectName <%s> loginShell <%s> schedHostType <%s>  numAskedHosts <%d> nxf <%d>  ",
                  reply,(nextJobId -1),
                  subReq.jobName,subReq.queue,
                  subReq.resReq,subReq.hostSpec,
                  subReq.subHomeDir,subReq.inFile,
                  subReq.outFile,subReq.errFile,
                  subReq.command,subReq.inFileSpool,
                  subReq.commandSpool,subReq.chkpntDir,
                  subReq.jobFile,subReq.fromHost,
                  subReq.cwd, subReq.preExecCmd, subReq.postExecCmd,
                  subReq.mailUser,subReq.projectName,
                  subReq.loginShell,subReq.schedHostType,
                  subReq.numAskedHosts,subReq.nxf);
    }

    if (sendBack (reply, &subReq, &submitReply, chfd) < 0) {
        return (-1);
    }
    return (0);

}


int
do_submitPackReq(XDR *xdrs,
                 int chfd,
                 struct sockaddr_in *from,
                 char *hostName,
                 struct LSFHeader *reqHdr,
                 struct lsfAuth *auth,
                 int *schedule,
                 int dispatch)
{
    static char             fname[] = "do_submitPackReq";
    struct submitPackReq    packReq;
    struct lenData          packedFiles;
    struct lenData          *jf_array = NULL;
    struct submitMbdReply   *replyArray = NULL;
    struct submitMbdReply   *submitReply;
    struct jData            *jobData;
    int                     fileCount = 0;
    int                     j, i, reply;
    int                     overallReply = LSBE_NO_ERROR;
    int                     successCount = 0;
    int                     failedCount = 0;
    int                     firstError = LSBE_NO_ERROR;

    if (logclass & (LC_TRACE | LC_EXEC | LC_COMM))
        ls_syslog(LOG_DEBUG, "%s: Entering this routine...; host=%s, socket=%d", fname, hostName, chanSock_(chfd));

    if (!xdr_submitPackReq(xdrs, &packReq, reqHdr)) {
        overallReply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_submitPackReq");
        goto sendback;
    }
    if (logclass & LC_COMM)
        ls_syslog(LOG_DEBUG, "%s: Processing %d jobs from %s",
                 fname, packReq.jobCount, sockAdd2Str_(from));

    if (mbdRcvJobFile(chfd, &packedFiles) == -1) {
        overallReply = LSBE_EOF;
        ls_syslog(LOG_ERR, "%s: Failed to receive files from %s",
                 fname, sockAdd2Str_(from));
        goto sendback;
    }
    if (unpackJobFiles(&packedFiles, &jf_array, &fileCount) == -1) {
        overallReply = LSBE_EOF;
        ls_syslog(LOG_ERR, "%s: Failed to unpack files from %s",
                 fname, sockAdd2Str_(from));
        FREEUP(packedFiles.data);
        goto sendback;
    }
    FREEUP(packedFiles.data);
    if (fileCount != packReq.jobCount) {
        overallReply = LSBE_BAD_ARG;
        ls_syslog(LOG_ERR, "%s: File count mismatch: expected %d, got %d",
                 fname, packReq.jobCount, fileCount);
        if (jf_array) {
            for (j = 0; j < fileCount; j++)
                FREEUP(jf_array[j].data);
            FREEUP(jf_array);
        }
        goto sendback;
    }

    /* Note: We use traditional getNextJobId() for each job instead of batch allocation
     * to avoid introducing thread lock complexity. batchAllocateJobIds() is kept
     * in mbd.job.c for future optimization if needed. */

    replyArray = (struct submitMbdReply *)
        calloc(packReq.jobCount, sizeof(struct submitMbdReply));
    if (!replyArray) {
        overallReply = LSBE_NO_MEM;
        ls_syslog(LOG_ERR, "%s: Failed to allocate reply array", fname);
        if (jf_array) {
            for (j = 0; j < fileCount; j++)
                FREEUP(jf_array[j].data);
            FREEUP(jf_array);
        }
        goto sendback;
    }
    
    /* Pre-allocate badJobName and pendLimitReason buffers to avoid malloc in loop */
    for (i = 0; i < packReq.jobCount; i++) {
        replyArray[i].badJobName = (char *) my_malloc(MAX_CMD_DESC_LEN, fname);
        replyArray[i].pendLimitReason = (char *) my_malloc(MAX_CMD_DESC_LEN, fname);
        if (!replyArray[i].badJobName || !replyArray[i].pendLimitReason) {
            overallReply = LSBE_NO_MEM;
            ls_syslog(LOG_ERR, "%s: Failed to allocate error buffers", fname);
            /* Clean up already allocated buffers */
            for (j = 0; j <= i; j++) {
                FREEUP(replyArray[j].badJobName);
                FREEUP(replyArray[j].pendLimitReason);
            }
            FREEUP(replyArray);
            if (jf_array) {
                for (j = 0; j < fileCount; j++)
                    FREEUP(jf_array[j].data);
                FREEUP(jf_array);
            }
            goto sendback;
        }

        replyArray[i].jobId = 0;
        replyArray[i].subTryInterval = subTryInterval;
        replyArray[i].queue = "";
        strcpy(replyArray[i].badJobName, "");
        strcpy(replyArray[i].pendLimitReason, "");
        replyArray[i].replyCode = LSBE_NOT_HANDLED;

    }

    if (logclass & LC_COMM)
        ls_syslog(LOG_DEBUG, "%s: Processing %d jobs", fname, packReq.jobCount);

    for (i = 0; i < packReq.jobCount; i++) {
        submitReply = &replyArray[i];
        jobData = NULL;

        /* Ensure processors are set to valid values */
        if (packReq.jobs[i].maxNumProcessors <= 0)
            packReq.jobs[i].maxNumProcessors = 1;
        if (packReq.jobs[i].numProcessors <= 0)
            packReq.jobs[i].numProcessors = 1;

        if (!(packReq.jobs[i].options & SUB_RLIMIT_UNIT_IS_KB))
            convertRLimit(packReq.jobs[i].rLimits, 1);

        reply = newJobWithFile(&packReq.jobs[i], submitReply, &jf_array[i],
                              auth, schedule, dispatch, &jobData,
                              0);  /* Use 0 to trigger traditional getNextJobId() */
        submitReply->replyCode = reply;
        if (reply == LSBE_NO_ERROR) {
            if (logclass & LC_COMM)
                ls_syslog(LOG_DEBUG, "%s: Job %d created, jobId=%lld",
                         fname, i, submitReply->jobId);
            setNextSchedTimeUponNewJob(jobData);
            successCount++;
        } else {
            if (logclass & (LC_TRACE | LC_EXEC))
                ls_syslog(LOG_DEBUG, "Job %d failed: reason <%d> JobName<%s> queue <%s> resReq <%s> hostSpec <%s> "
                                     "command <%s> fromHost <%s> cwd <%s>, LSB_PACK_SKIP_ERROR = %d.",
                         i, reply, packReq.jobs[i].jobName, packReq.jobs[i].queue,
                         packReq.jobs[i].resReq, packReq.jobs[i].hostSpec,
                         packReq.jobs[i].command, packReq.jobs[i].fromHost,
                         packReq.jobs[i].cwd, packSkipErrFlag);
            submitReply->jobId = 0;
            submitReply->queue = packReq.jobs[i].queue;
            if (firstError == LSBE_NO_ERROR)
                firstError = reply;
            failedCount++;
            if (packSkipErrFlag == FALSE) {
                break;
            }
        }
    }

sendback:
    if (sendBackPack(overallReply, successCount, firstError,
                     replyArray, packReq.jobCount, failedCount, chfd) < 0)
        return (-1);

    for (j = 0; j < fileCount; j++){
        FREEUP(replyArray[j].badJobName);
        FREEUP(replyArray[j].pendLimitReason);
        if(jf_array) FREEUP(jf_array[j].data);
    }
    FREEUP(jf_array);
    FREEUP(replyArray);

    if (logclass & LC_COMM)
        ls_syslog(LOG_DEBUG, "%s: Completed processing %d jobs from %s",
                 fname, packReq.jobCount, sockAdd2Str_(from));
    return (0);
}


int
checkUseSelectJgrps(struct LSFHeader *reqHdr, struct jobInfoReq *req)
{

    if (req->jobId != 0 && !(req->options & JGRP_ARRAY_INFO))
        return(FALSE);


    if ((req->jobName[0] == '\0') &&
        !(req->options & JGRP_ARRAY_INFO))
        return(FALSE);

    return(TRUE);
}


int
do_jobInfoReq(XDR *xdrs,
              int chfd,
              struct sockaddr_in *from,
               struct LSFHeader *reqHdr,
              int schedule)
{
    static char             fname[] = "do_jobInfoReq";
    char                    *reply_buf = NULL;
    char                   *buf = NULL;
    XDR                     xdrs2;
    struct jobInfoReq       jobInfoReq;
    struct jobInfoReq       syncJobInfoReq;
    struct jobInfoHead      jobInfoHead;
    int                     reply = 0;
    int                     i, len, listSize = 0;
    int                     baseListSize = 0;
    int                     syncListSize = 0;
    int                     nodeArraySize = 0;
    int                     syncReply = LSBE_NO_JOB;
    struct LSFHeader        replyHdr;
    struct nodeList        *jgrplist = NULL;
    struct nodeList        *syncJgrplist = NULL;
    struct jData          **joblist = NULL;
    struct jData          **syncJobList = NULL;
    struct jobMetaData    **syncJobMetaList = NULL;
    int                     selectJgrpsFlag = FALSE;
    int                     syncMode = QMBD_JOB_SYNC_OFF;
    struct hData *hPtr;
    char                   *syncJobName = NULL;
    char                   *outputFields = NULL;
    int                     requestOptions = 0;
    if (logclass & (LC_TRACE | LC_COMM))
        ls_syslog(LOG_DEBUG, "%s: Entering this routine...; channel=%d", fname,chfd);

    memset(&jobInfoReq, 0, sizeof(struct jobInfoReq));
    jobInfoHead.hostNames = NULL;
    jobInfoHead.jobIds  = NULL;

    if (!xdr_jobInfoReq(xdrs, &jobInfoReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_jobInfoReq");
    } else if (jobInfoReq.host[0] != '\0'
               && getHGrpData(jobInfoReq.host) == NULL
               && !Gethostbyname_(jobInfoReq.host)
               && (strcmp(jobInfoReq.host, LOST_AND_FOUND) != 0))
        reply = LSBE_BAD_HOST;
    else {
        if ((logclass & (LC_TRACE | LC_COMM))
            && jobInfoReq.outputFields != NULL
            && jobInfoReq.outputFields[0] != '\0') {
            ls_syslog(LOG_DEBUG, "%s: custom output fields: %s",
                      fname, jobInfoReq.outputFields);
        }
        if (jobInfoReq.outputFields && jobInfoReq.outputFields[0] != '\0')
            outputFields = safeSave(jobInfoReq.outputFields);
        requestOptions = jobInfoReq.options;
        syncJobInfoReq = jobInfoReq;
        if (isQmbd)
            syncMode = qmbdJobSyncMode;
        if (jobInfoReq.jobName != NULL)
            syncJobInfoReq.jobName = syncJobName = safeSave(jobInfoReq.jobName);
        if ((selectJgrpsFlag = checkUseSelectJgrps(reqHdr, &jobInfoReq))
            == TRUE) {
            reply = selectJgrps(&jobInfoReq, (void **)&jgrplist, &baseListSize);
            syncReply = selectQmbdSyncJgrpsByMode(syncMode, &syncJobInfoReq,
                                                  &syncJgrplist,
                                                  &syncJobMetaList,
                                                  &syncListSize);
            reply = mergeQmbdSyncReply(reply, syncReply);

            if (syncMode == QMBD_JOB_SYNC_SHM) {
                listSize = baseListSize;
            } else {
                listSize = baseListSize + syncListSize;
                nodeArraySize = baseListSize;
                for (i = baseListSize; reply == LSBE_NO_ERROR && i < listSize; i++) {
                    if (ensureNodeListCapacity(&jgrplist, i, &nodeArraySize)
                        != LSBE_NO_ERROR) {
                        reply = LSBE_NO_MEM;
                        break;
                    }
                    jgrplist[i] = syncJgrplist[i - baseListSize];
                }
                FREEUP(syncJgrplist);
                if (reply != LSBE_NO_ERROR && reply != LSBE_NO_JOB) {
                    FREEUP(jgrplist);
                    jgrplist = NULL;
                    listSize = 0;
                }
            }
        }
        else {
            reply = selectJobs(&jobInfoReq, &joblist, &baseListSize);
            syncReply = selectQmbdSyncJobsByMode(syncMode, &syncJobInfoReq,
                                                 &syncJobList,
                                                 &syncJobMetaList,
                                                 &syncListSize);
            reply = mergeQmbdSyncReply(reply, syncReply);
            /*
             * Incremental sync entries are newer than the base snapshot.  For
             * LAST_JOB, keep the sync-side match when one exists.
             */
            if ((syncMode == QMBD_JOB_SYNC_SHM
                 || syncMode == QMBD_JOB_SYNC_SOCKET)
                && (jobInfoReq.options & LAST_JOB)) {
                if (syncListSize)
                    baseListSize = 0;
                else if (baseListSize)
                    baseListSize = 1;
            }

            listSize = (syncMode == QMBD_JOB_SYNC_SHM) ?
                       baseListSize : baseListSize + syncListSize;
            for (i = 0; i < baseListSize; i++) {
                if (ensureNodeListCapacity(&jgrplist, i, &nodeArraySize)
                    != LSBE_NO_ERROR) {
                    reply = LSBE_NO_MEM;
                    break;
                }
                jgrplist[i].info = (void *)joblist[i];
                jgrplist[i].isJData = TRUE;
            }
            if (syncMode != QMBD_JOB_SYNC_SHM) {
                for (; reply == LSBE_NO_ERROR && i < listSize; i++) {
                    if (ensureNodeListCapacity(&jgrplist, i, &nodeArraySize)
                        != LSBE_NO_ERROR) {
                        reply = LSBE_NO_MEM;
                        break;
                    }
                    jgrplist[i].info = (void *)syncJobList[i - baseListSize];
                    jgrplist[i].isJData = TRUE;
                }
            }

            FREEUP(syncJobList);
            FREEUP(joblist);
            if (reply != LSBE_NO_ERROR && reply != LSBE_NO_JOB) {
                FREEUP(jgrplist);
                jgrplist = NULL;
                listSize = 0;
            }
        }
        FREEUP(syncJobName);
    }
    xdr_lsffree(xdr_jobInfoReq, (char *) &jobInfoReq, reqHdr);

    /*
     * SHM results are returned as metadata-backed XDR records after the normal
     * jData/jgrp records.  Socket results are already replayed as qmbd-local
     * jData nodes and are counted in listSize.
     */
    jobInfoHead.numJobs = listSize
                          + ((syncMode == QMBD_JOB_SYNC_SHM) ?
                             syncListSize : 0);

    if (jobInfoHead.numJobs > 0)
        jobInfoHead.jobIds = my_calloc(jobInfoHead.numJobs,
                                       sizeof(LS_LONG_INT), fname);
    for (i = 0; i < listSize; i++){
        if (!jgrplist[i].isJData)
            jobInfoHead.jobIds[i] = 0;
        else
            jobInfoHead.jobIds[i] = ((struct jData *)jgrplist[i].info)->jobId;
    }
    if (syncMode == QMBD_JOB_SYNC_SHM) {
        int metaIdx;
        for (metaIdx = 0; metaIdx < syncListSize; metaIdx++)
            jobInfoHead.jobIds[listSize + metaIdx] = syncJobMetaList[metaIdx]->jobId;
    }

    i = jobInfoHead.numHosts = 0;
    if (requestOptions & HOST_NAME) {
        /* index 0 is the aggregate entry from the upstream resource API. */
        jobInfoHead.hostNames = my_calloc(numofhosts() + 1,
                                          sizeof(char *), fname);
        jobInfoHead.hostNames[0] = "all hosts";
        i = 1;
        for (hPtr = (struct hData *)hostList->forw;
             hPtr != (void *)hostList;
             hPtr = (struct hData *)hPtr->forw) {
            jobInfoHead.hostNames[i] = hPtr->host;
            ++i;
        }

        jobInfoHead.numHosts = numofhosts() + 1;
    }

    len = sizeof(struct jobInfoHead)
        + jobInfoHead.numJobs * sizeof(LS_LONG_INT)
        + jobInfoHead.numHosts * (sizeof(char *) + MAXHOSTNAMELEN)
        + 100;

    reply_buf = (char *) my_malloc(len, fname);
    xdrmem_create(&xdrs2, reply_buf, len, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;

    if (!xdr_encodeMsgVersion(&xdrs2, (char *) &jobInfoHead, &replyHdr,
                       xdr_jobInfoHead, 0, NULL,
                       reqHdr->opCode == BATCH_OUTPUT
                       ? _VOLCLAVA_VERSION2_3_ : VOLCLAVA_VERSION)) {
        FREEUP (reply_buf);
        freeJobHead (&jobInfoHead);
        ls_syslog(LOG_ERR, I18N_FUNC_S_FAIL, fname,
                  "xdr_encodeMsg", "jobInfoHead");
        xdr_destroy(&xdrs2);
        FREEUP (jgrplist);
        FREEUP(outputFields);
        return(-1);
    }
    len = XDR_GETPOS(&xdrs2);

    {
        if (chanWriteNonBlock_(chfd, reply_buf, len, DEF_WRITE_TIMEOUT) != len) {
            ls_syslog(LOG_ERR, I18N_FUNC_FAIL_M, fname, "chanWriteNonBlock_");
            FREEUP (reply_buf);
            freeJobHead (&jobInfoHead);
            FREEUP (jgrplist);
            xdr_destroy(&xdrs2);
            FREEUP(outputFields);
            return(-1);
        }
    }
    FREEUP (reply_buf);

    xdr_destroy(&xdrs2);
    freeJobHead (&jobInfoHead);
    if (reply != LSBE_NO_ERROR ||
        (requestOptions & (JOBID_ONLY|JOBID_ONLY_ALL))) {
        FREEUP(syncJobMetaList);
        FREEUP (jgrplist);
        FREEUP(outputFields);
        return(0);
    }
    for (i = 0; i < listSize; i++) {
        if (jgrplist[i].isJData
            && (IS_JOB_OUTPUT(reqHdr)
                ? ((len = packJobOutput((struct jData *)jgrplist[i].info,
                                        listSize + (syncMode == QMBD_JOB_SYNC_SHM ? syncListSize : 0) - 1 - i, &buf,
                                        reqHdr->version,
                                        outputFields)) < 0)
                : ((len = packJobInfo((struct jData *)jgrplist[i].info,
                                      listSize + (syncMode == QMBD_JOB_SYNC_SHM ? syncListSize : 0) - 1 - i, &buf, schedule,
                                      requestOptions, reqHdr->version,
                                      outputFields)) < 0))) {
            ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "packJobInfo");
            FREEUP (jgrplist);
            FREEUP(outputFields);
            return(-1);
        }
        if ( !jgrplist[i].isJData &&
             ((len = packJgrpInfo ((struct jgTreeNode *)jgrplist[i].info,
                                   listSize + (syncMode == QMBD_JOB_SYNC_SHM ? syncListSize : 0) - 1 - i, &buf, schedule, reqHdr->version)) < 0)) {
            ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "packJgrpInfo");
            FREEUP (jgrplist);
            FREEUP(outputFields);
            return(-1);
        }

        {
            if (chanWriteNonBlock_(chfd, buf, len, DEF_WRITE_TIMEOUT) != len) {
                ls_syslog(LOG_ERR, I18N_FUNC_FAIL_M, fname, "chanWriteNonBlock_");
                FREEUP(buf);
                FREEUP(jgrplist);
                FREEUP(outputFields);
                return(-1);
            }
        }
        FREEUP(buf);
    }
    /*
     * SHM sync does not rebuild full jData objects in qmbd.  The metadata
     * carries an encoded jobInfo payload. Each response must use the
     * remaining count for this query, not the count stored in the cache.
     */
    if (syncMode == QMBD_JOB_SYNC_SHM) {
        for (i = 0; i < syncListSize; i++) {
            if ((IS_JOB_OUTPUT(reqHdr)
                 ? chanWriteQmbdShmJobOutput(chfd, syncJobMetaList[i],
                     syncListSize - i - 1, reqHdr->version, outputFields)
                 : chanWriteQmbdShmJobXdr(chfd, syncJobMetaList[i],
                     syncListSize - i - 1, reqHdr->version)) < 0) {
                FREEUP(syncJobMetaList);
                FREEUP(jgrplist);
                FREEUP(outputFields);
                return(-1);
            }
        }
    }
    FREEUP(syncJobMetaList);
    FREEUP (jgrplist);
    FREEUP(outputFields);
    if(!isQmbd)
        chanClose_(chfd);
    return(0);
}

static int
packJgrpInfo(struct jgTreeNode * jgNode, int remain, char **replyBuf, int schedule, int version)
{
    struct jobInfoReply jobInfoReply;
    struct submitReq jobBill;
    struct LSFHeader hdr;
    char  *request_buf = NULL;
    static char fname[] = "packJgrpInfo";
    XDR xdrs;
    int i, len;

    jobInfoReply.jobId        = 0;
    jobInfoReply.numReasons   = 0;
    jobInfoReply.reasons      = 0;
    jobInfoReply.subreasons   = 0;

    jobInfoReply.startTime    = 0;
    jobInfoReply.predictedStartTime = 0;
    jobInfoReply.endTime      = 0;

    jobInfoReply.cpuTime      = 0;
    jobInfoReply.numToHosts   = 0;
    jobInfoReply.jobBill      = &jobBill;

    jobInfoReply.jType             = jgNode->nodeType;
    jobInfoReply.parentGroup       = jgrpNodeParentPath(jgNode);
    jobInfoReply.jName             = jgNode->name;
    jobInfoReply.jobBill->jobName  = jgNode->name;

    jobInfoReply.nIdx = 0;
    len = 4 * MAX_LSB_NAME_LEN + 3 * MAXLINELEN + 2 * MAXHOSTNAMELEN
        + 7 * MAXFILENAMELEN + sizeof(struct submitReq)
        + sizeof(struct jobInfoReply)
        + MAX_LSB_NAME_LEN + 2 * MAXFILENAMELEN
        + sizeof(time_t)
        + strlen(jobInfoReply.jobBill->dependCond)
        + 100
        + sizeof(int)
        + strlen(jobInfoReply.parentGroup)
        + strlen(jobInfoReply.jName)
        + (NUM_JGRP_COUNTERS + 1) * sizeof(int);

    len = (len * 4) / 4;

    request_buf = (char *) my_malloc(len, "packJgrpInfo");
    xdrmem_create(&xdrs, request_buf, len, XDR_ENCODE);
    initLSFHeader_(&hdr);
    hdr.reserved = MIN(remain, USHRT_MAX);
    hdr.version = version;

    if (!xdr_encodeMsgVersion(&xdrs, (char *) &jobInfoReply,
                       &hdr, xdr_jobInfoReply, 0, NULL,
                       MIN(version, VOLCLAVA_PROTOCOL_VERSION))) {
        ls_syslog(LOG_ERR, I18N_FUNC_S_FAIL, fname,
                  "xdr_encodeMsg", "jobInfoReply");
        xdr_destroy(&xdrs);
        FREEUP (request_buf);
        return -1;
    }
    i = XDR_GETPOS(&xdrs);
    *replyBuf = request_buf;
    xdr_destroy(&xdrs);
    return (i);

}

static int
jobInfoReplyXdrBufLen(struct jobInfoReply *jobInfoReplyPtr)
{
    struct jobInfoReply jobInfoReply = *jobInfoReplyPtr;
    int len = 0;
    int i;

    len = sizeof(struct jobInfoReply);
    len += jobInfoReply.numReasons * sizeof(int);
    len += jobInfoReply.numToHosts * ALIGNWORD_(MAXHOSTNAMELEN);
    len += 2 * jobInfoReply.nIdx * sizeof(float);
    len += ALIGNWORD_(MAXLSFNAMELEN);
    len += ALIGNWORD_(strlen(jobInfoReply.execUsername) + 1);
    len += ALIGNWORD_(strlen(jobInfoReply.execHome) + 1);
    len += ALIGNWORD_(strlen(jobInfoReply.execCwd) + 1);
    len += ALIGNWORD_(strlen(jobInfoReply.parentGroup) + 1);
    len += ALIGNWORD_(strlen(jobInfoReply.jName) + 1);

    len += sizeof(jobInfoReply.runRusage);
    len += jobInfoReply.runRusage.npgids * sizeof(int);



    len += jobInfoReply.runRusage.npids * (NET_INTSIZE_ + sizeof(struct pidInfo));

    len += sizeof(struct submitReq);
    len += ALIGNWORD_(strlen(jobInfoReply.jobBill->jobName) + 1);
    len += ALIGNWORD_(strlen(jobInfoReply.jobBill->queue) + 1);
    for (i = 0; i < jobInfoReply.jobBill->numAskedHosts; i++)
        len += ALIGNWORD_(strlen(jobInfoReply.jobBill->askedHosts[i]) + 1);
    len += ALIGNWORD_(strlen(jobInfoReply.jobBill->resReq) + 1);
    len += ALIGNWORD_(MAXHOSTNAMELEN);
    len += ALIGNWORD_(strlen(jobInfoReply.jobBill->dependCond) + 1);
    len += ALIGNWORD_(MAXFILENAMELEN);
    len += ALIGNWORD_(MAXFILENAMELEN);
    len += ALIGNWORD_(MAXFILENAMELEN);
    len += ALIGNWORD_(MAXFILENAMELEN);
    len += ALIGNWORD_(strlen(jobInfoReply.jobBill->command) + 1);
    len += ALIGNWORD_(MAXFILENAMELEN);
    len += jobInfoReply.jobBill->nxf * sizeof(struct xFile);
    len += ALIGNWORD_(MAXFILENAMELEN);
    len += ALIGNWORD_(MAXHOSTNAMELEN);
    len += ALIGNWORD_(MAXFILENAMELEN);
    len += ALIGNWORD_(strlen(jobInfoReply.jobBill->preExecCmd) + 1);
    len += ALIGNWORD_(strlen(jobInfoReply.jobBill->postExecCmd) + 1);
    len += ALIGNWORD_(strlen(jobInfoReply.jobBill->mailUser) + 1);
    len += ALIGNWORD_(strlen(jobInfoReply.jobBill->projectName) + 1);
    len += ALIGNWORD_(strlen(jobInfoReply.jobBill->loginShell) + 1);
    len += ALIGNWORD_(strlen(jobInfoReply.jobBill->schedHostType) + 1);
    len += ALIGNWORD_(strlen(jobInfoReply.jobBill->jobDesc) + 1);
    len += ALIGNWORD_(strlen(jobInfoReply.mergedResReq) + 1);
    len += ALIGNWORD_(strlen(jobInfoReply.effeResReq) + 1);

    for (i = 0; i < jobInfoReply.numLimitDetail; i++) {
        const char *ln = jobInfoReply.limitDetailTb[i].limitName;
        const char *rn = jobInfoReply.limitDetailTb[i].resName;
        len += ALIGNWORD_((ln ? strlen(ln) : 0) + 1);
        len += ALIGNWORD_((rn ? strlen(rn) : 0) + 1);
        len += sizeof(float) + sizeof(int) + sizeof(int);
    }

    return(len);
}

/*
 * Serialize job information into an XDR-encoded reply buffer
 * Constructs a jobInfoReply structure from the job data, including
 * scheduling reasons, load values, and host information, then encodes
 * it into a reply buffer for sending to the client
 * @param[in] jobData: Pointer to the job data structure
 * @param[in] remain: Remaining number of jobs to pack in this batch
 * @param[out] replyBuf: Pointer to the encoded reply buffer
 * @param[in] schedule: Scheduling flag
 * @param[in] options: Query options
 * @param[in] version: Protocol version
 * @return: Length of the encoded reply buffer
 */

/* Copy a daemon-side limitDetail into an RPC limitDetailEnt. Fields are
 * identical; strings are references into generalRLConf (static, owned by
 * daemon), so no allocation is done. */
static struct limitDetailEnt
toLimitDetailEnt(const struct limitDetail *d)
{
    struct limitDetailEnt e;
    e.limitName = d->limitName;
    e.resName = d->resName;
    e.value = d->value;
    e.isPercent = d->isPercent;
    e.hostId = d->hostId;
    return e;
}

int
packJobInfo(struct jData * jobData,
            int remain,
            char **replyBuf,
            int schedule,
            int options, int version, const char *outputFields)
{
    static char fname[] = "packJobInfo";
    struct jobInfoReply jobInfoReply;
    struct submitReq jobBill;
    struct LSFHeader hdr;
    struct hData *hPtr;
    char *request_buf = NULL;
    int *reasonTb = NULL;
    int *jReasonTb;
    struct limitDetailEnt *limitDetailTb = NULL;
    struct limitDetailEnt *detailByHostId = NULL;
    struct limitDetailEnt emptyDetail;
    XDR xdrs;
    int i;
    int k;
    int len;
    int svReason;
    int *pkHReasonTb;
    int *pkQReasonTb;
    int *pkUReasonTb;
    float *loadSched = NULL;
    float *loadStop = NULL;
    float *cpuFactor;
    float one = 1.0;
    float cpuF;
    char  fullName[MAXPATHLEN];
    struct jgTreeNode *jgNode;
    int job_numReasons;
    int *job_reasonTb;

    job_numReasons = jobData->numReasons;
    job_reasonTb = jobData->reasonTb;

    memset(&emptyDetail, 0, sizeof(emptyDetail));
    if (reasonTb == NULL) {
        reasonTb = my_calloc(numofhosts() + 1, sizeof(int), fname);
        jReasonTb = my_calloc(numofhosts() + 1, sizeof(int), fname);
    }
    /* limitDetailTb parallels the output reasonTb (size numofhosts()+1);
     * detailByHostId is indexed by hostId for staging job-level details. */
    limitDetailTb = my_calloc(numofhosts() + 1, sizeof(struct limitDetailEnt),
                              fname);
    detailByHostId = my_calloc(numofhosts() + 1,
                               sizeof(struct limitDetailEnt), fname);

    jobInfoReply.jobId = jobData->jobId;
    jobInfoReply.startTime = jobData->startTime;
    jobInfoReply.predictedStartTime = jobData->predictedStartTime;
    jobInfoReply.endTime = jobData->endTime;
    jobInfoReply.cpuTime = jobData->cpuTime;
    jobInfoReply.idleFactor = jobData->idleFactor;
    jobInfoReply.numToHosts = jobData->numHostPtr;
    jobInfoReply.toHosts = NULL;
    jobInfoReply.chargedSAAP = (jobData->sa ? jobData->sa->path : "");
    jobInfoReply.mergedResReq = (jobData->shared->mergedResReqEnt ? GET_JOB_MERGED_RES_REQ_STR(jobData): "");
    jobInfoReply.effeResReq = (jobData->effeResReqEnt ? GET_JOB_EFFE_RES_REQ_STR(jobData): "");
    jobInfoReply.maxMem = jobData->maxMem;
    jobInfoReply.avgMem = jobData->avgMem;


    if (jobData->jStatus & JOB_STAT_UNKWN)
        jobInfoReply.status = JOB_STAT_UNKWN;
    else
        jobInfoReply.status = jobData->jStatus;
    jobInfoReply.status &= MASK_INT_JOB_STAT;

    if (IS_SUSP (jobData->jStatus))
        jobInfoReply.reasons = (~SUSP_MBD_LOCK & jobData->newReason);
    else
        jobInfoReply.reasons = jobData->newReason;
    jobInfoReply.subreasons = jobData->subreasons;
    jobInfoReply.reasonTb = reasonTb;
    jobInfoReply.limitDetailTb = limitDetailTb;
    jobInfoReply.numLimitDetail = 0;

    if (logclass & LC_PEND)
        ls_syslog(LOG_DEBUG3, "%s: job=%s, rs=%d, nrs=%d srs=%d, qNrs=%d, jNrs=%d nLsb=%d nQU=%d mStage=%d", fname, lsb_jobid2str(jobData->jobId), jobData->oldReason, jobData->newReason, jobData->subreasons, jobData->qPtr->numReasons, job_numReasons, numLsbUsable, jobData->qPtr->numUsable, mSchedStage);


    if (IS_PEND (jobData->jStatus) && !(options & NO_PEND_REASONS)) {
        int useNewRs = TRUE;

        if (mSchedStage != 0 && !(jobData->processed & JOB_STAGE_DISP))
            useNewRs = FALSE;
        if (useNewRs) {
            svReason = jobData->newReason;
        } else {
            svReason = jobData->oldReason;
        }

        jobInfoReply.numReasons = 0;
        jobInfoReply.numLimitDetail = 0;
        if (svReason) {
            /* single job-scope reason: pairs with limitDetail[0] if the
             * job recorded one for newReason (numReasons==0 mode). */
            jobInfoReply.reasonTb[jobInfoReply.numReasons++] = svReason;
            if (jobData->numPendLimitDetail > 0
                && jobData->pendLimitDetail[0].limitName != NULL) {
                limitDetailTb[0] = toLimitDetailEnt(&jobData->pendLimitDetail[0]);
                jobInfoReply.numLimitDetail = 1;
            } else {
                limitDetailTb[0] = emptyDetail;
            }
        } else {

            pkHReasonTb = hReasonTb[0];
            pkQReasonTb = jobData->qPtr->reasonTb[0];
            pkUReasonTb = jobData->uPtr->reasonTb[0];
            for (i = 0; i <= numofhosts(); i ++) {
                if (i > 0 && jobData->numAskedPtr > 0
                    && jobData->askedOthPrio < 0)
                    jReasonTb[i] = PEND_HOST_USR_SPEC;
                else
                    jReasonTb[i] = 0;
                detailByHostId[i] = emptyDetail;
            }

            for (i = 0; i < jobData->numAskedPtr; i++) {
                k = jobData->askedPtr[i].hData->hostId;
                jReasonTb[k] = 0;
            }
            for (i = 0; i < job_numReasons; i++) {
                if (job_reasonTb[i]) {
                    GET_HIGH(k, job_reasonTb[i]);
                    if (k > numofhosts()
                        || jReasonTb[k] == PEND_HOST_USR_SPEC)
                        continue;
                    jReasonTb[k] = job_reasonTb[i];
                    /* stage matching limitDetail (jobData->pendLimitDetail
                     * is index-aligned with job_reasonTb). */
                    if (i < jobData->numPendLimitDetail
                        && jobData->pendLimitDetail[i].limitName != NULL)
                        detailByHostId[k] = toLimitDetailEnt(&jobData->pendLimitDetail[i]);
                }
            }
            if (svReason == 0) {
                if (logclass & LC_PEND)
                    ls_syslog(LOG_DEBUG2, "%s: Get h/u/q reasons", fname);
                k = 0;

                /* job-level reasons (hostId=0 = "all hosts") */
                if (jReasonTb[0]) {
                    jobInfoReply.reasonTb[k] = jReasonTb[0];
                    limitDetailTb[k] = detailByHostId[0];
                    k++;
                }

                /* traverse the list of hosts
                 */
                for (hPtr = (struct hData *)hostList->back;
                     hPtr != (void *)hostList;
                     hPtr = (struct hData *)hPtr->back) {

                    i = hPtr->hostId;
                    if (jReasonTb[i] == PEND_HOST_USR_SPEC)
                        continue;

                    if (pkQReasonTb[i] == PEND_HOST_QUE_MEMB)
                        continue;

                    if (!isHostQMember(hPtr, jobData->qPtr))
                        continue;

                    if (pkHReasonTb[i]) {
                        jobInfoReply.reasonTb[k] = pkHReasonTb[i];
                        PUT_HIGH(jobInfoReply.reasonTb[k], i);
                        limitDetailTb[k] = emptyDetail;
                        k++;
                        if (debug && (logclass & LC_PEND))
                            ls_syslog(LOG_DEBUG2, "%s: hReasonTb[%d]=%d",
                                      fname, i, pkHReasonTb[i]);
                        continue;
                    }
                    if (pkQReasonTb[i]) {
                        jobInfoReply.reasonTb[k] = pkQReasonTb[i];
                        PUT_HIGH(jobInfoReply.reasonTb[k], i);
                        limitDetailTb[k] = emptyDetail;
                        k++;
                        if (debug && (logclass & LC_PEND))
                            ls_syslog(LOG_DEBUG2, "%s: qReason[%d]=%d",
                                      fname, i, pkQReasonTb[i]);
                        continue;
                    }
                    if (pkUReasonTb[i]) {
                        jobInfoReply.reasonTb[k] = pkUReasonTb[i];
                        PUT_HIGH(jobInfoReply.reasonTb[k], i);
                        limitDetailTb[k] = emptyDetail;
                        k++;
                        if (debug && (logclass & LC_PEND))
                            ls_syslog(LOG_DEBUG2, "%s: uReason[%d]=%d",
                                      fname, i, pkUReasonTb[i]);
                        continue;
                    }
                    if (jReasonTb[i]) {
                        jobInfoReply.reasonTb[k] = jReasonTb[i];
                        limitDetailTb[k] = detailByHostId[i];
                        k++;
                        if (debug && (logclass & LC_PEND)) {
                            int rs;
                            GET_LOW(rs, jReasonTb[i]);
                            ls_syslog(LOG_DEBUG2, "%s: jReason[%d]=%d",
                                      fname, i, rs);
                        }
                        continue;
                    }

                } /* for (hPtr = hostList->back; ...; ...) */
            }
            jobInfoReply.numReasons = k;
            jobInfoReply.numLimitDetail = k;
        }
    } else
        jobInfoReply.numReasons = 0;


    if (jobData->numHostPtr > 0) {
        jobInfoReply.toHosts = my_calloc(jobData->numHostPtr,
                                         sizeof(char *), fname);
        for (i = 0; i < jobData->numHostPtr; i++) {
            jobInfoReply.toHosts[i] = safeSave(jobData->hPtr[i]->host);
        }
    }

    jobInfoReply.nIdx = allLsInfo->numIndx;
    if (!loadSched) {

        loadSched = calloc(allLsInfo->numIndx, sizeof(float *));
        loadStop = calloc(allLsInfo->numIndx, sizeof(float *));

        if ((!loadSched) || (!loadStop)) {
            ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "malloc");
            mbdDie(MASTER_FATAL);
        }
    }

    if ((jobData->numHostPtr > 0) && (jobData->hPtr[0] != NULL)) {
        jobInfoReply.loadSched = loadSched;
        jobInfoReply.loadStop = loadStop;

        assignLoad(loadSched, loadStop, jobData->qPtr, jobData->hPtr[0]);
    } else {
        jobInfoReply.loadSched = jobData->qPtr->loadSched;
        jobInfoReply.loadStop = jobData->qPtr->loadStop;
    }

    jobInfoReply.userName = jobData->userName;
    jobInfoReply.userId = jobData->userId;

    jobInfoReply.exitStatus = jobData->exitStatus;
    jobInfoReply.execUid = jobData->execUid;
    if (!jobData->execHome)
        jobInfoReply.execHome = "";
    else
        jobInfoReply.execHome = jobData->execHome;

    if (!jobData->execCwd)
        jobInfoReply.execCwd = "";
    else
        jobInfoReply.execCwd = jobData->execCwd;

    if (!jobData->execUsername)
        jobInfoReply.execUsername = "";
    else
        jobInfoReply.execUsername = jobData->execUsername;

    jobInfoReply.reserveTime = jobData->reserveTime;
    jobInfoReply.jobPid = jobData->jobPid;
    jobInfoReply.port = jobData->port;
    jobInfoReply.jobPriority = jobData->jobPriority;

    jobInfoReply.jobBill = &jobBill;
    copyJobBill (&jobData->shared->jobBill, jobInfoReply.jobBill, FALSE);
    if (jobInfoReply.jobBill->options2 & SUB2_USE_DEF_PROCLIMIT) {

        jobInfoReply.jobBill->numProcessors = 1;
        jobInfoReply.jobBill->maxNumProcessors = 1;
    }
    if (jobInfoReply.jobBill->jobName)
        FREEUP(jobInfoReply.jobBill->jobName);
    fullJobName_r(jobData, fullName);
    jobInfoReply.jobBill->jobName = safeSave(fullName);
    if (jobInfoReply.jobBill->queue)
        FREEUP(jobInfoReply.jobBill->queue);
    jobInfoReply.jobBill->queue = safeSave(jobData->qPtr->queue);


    cpuFactor = NULL;
    if ((jobData->numHostPtr > 0) && (jobData->hPtr[0] != NULL)
        && !IS_PEND (jobData->jStatus)
        && ! (jobData->hPtr[0]->flags & HOST_LOST_FOUND)) {
        cpuFactor = &jobData->hPtr[0]->cpuFactor;
        FREEUP (jobInfoReply.jobBill->hostSpec);
        jobInfoReply.jobBill->hostSpec = safeSave(jobData->hPtr[0]->host);
    } else {
        if (getModelFactor_r(jobInfoReply.jobBill->hostSpec, &cpuF) < 0) {
            cpuFactor = getHostFactor(jobInfoReply.jobBill->hostSpec);
            if (cpuFactor == NULL) {
                cpuFactor = getHostFactor(jobInfoReply.jobBill->fromHost);
                if (cpuFactor != NULL) {
                    cpuF = *cpuFactor;
                    cpuFactor = &cpuF;
                }
                if (cpuFactor == NULL) {
                    ls_syslog(LOG_ERR, "\
%s: Cannot find cpu factor for hostSpec %s; cpuFactor is set to 1.0",
                              fname, jobInfoReply.jobBill->fromHost);
                    cpuFactor = &one;
                }
            } else {
                cpuF = *cpuFactor;
                cpuFactor = &cpuF;
            }
        } else {
            cpuFactor = &cpuF;
        }
    }
    if (cpuFactor != NULL && *cpuFactor > 0) {

        if (jobInfoReply.jobBill->rLimits[LSF_RLIMIT_CPU] > 0)
            jobInfoReply.jobBill->rLimits[LSF_RLIMIT_CPU] /= *cpuFactor;
        if (jobInfoReply.jobBill->rLimits[LSF_RLIMIT_RUN] > 0)
            jobInfoReply.jobBill->rLimits[LSF_RLIMIT_RUN] /= *cpuFactor;
    }

    jgNode = jobData->jgrpNode;
    jobInfoReply.jType    = jobData->nodeType;
    jobInfoReply.parentGroup = jgrpNodeParentPath(jgNode);
    jobInfoReply.jName        = jgNode->name;

    if ( jgNode->nodeType == JGRP_NODE_ARRAY ) {
        for (i = 0; i < NUM_JGRP_COUNTERS; i++)
            jobInfoReply.counter[i] = ARRAY_DATA(jgNode)->counts[i];
    }

    jobInfoReply.jRusageUpdateTime = jobData->jRusageUpdateTime;

    memcpy(&jobInfoReply.runRusage,
           &jobData->runRusage, sizeof(struct jRusage));

    projectJobInfoReply(&jobInfoReply, outputFields);

    len = jobInfoReplyXdrBufLen(&jobInfoReply);
    len += 1024;

    FREEUP (request_buf);
    request_buf = my_malloc(len, "packJobInfo");
    xdrmem_create(&xdrs, request_buf, len, XDR_ENCODE);
    initLSFHeader_(&hdr);
    hdr.reserved = MIN(remain, USHRT_MAX);
    hdr.version = version;

    if (!xdr_encodeMsgVersion(&xdrs, (char *) &jobInfoReply,
                       &hdr, xdr_jobInfoReply, 0, NULL,
                       MIN(version, VOLCLAVA_PROTOCOL_VERSION))) {
        ls_syslog(LOG_ERR, I18N_FUNC_S_FAIL, fname,
                  "xdr_encodeMsg", "jobInfoReply");
        xdr_destroy(&xdrs);
        freeJobInfoReply (&jobInfoReply);
        FREEUP(reasonTb);
        FREEUP(jReasonTb);
        FREEUP(limitDetailTb);
        FREEUP(detailByHostId);
        FREEUP(loadSched);
        FREEUP(loadStop);
        FREEUP (request_buf);
        return -1;
    }
    FREEUP(reasonTb);
    FREEUP(jReasonTb);
    FREEUP(limitDetailTb);
    FREEUP(detailByHostId);
    FREEUP(loadSched);
    FREEUP(loadStop);
    freeJobInfoReply (&jobInfoReply);
    i = XDR_GETPOS(&xdrs);
    *replyBuf = request_buf;
    xdr_destroy(&xdrs);
    return (i);

}

static unsigned int
jobOutputFieldMask(const char *fields)
{
    unsigned int mask = (unsigned int)OUTPUT_MASK(fields, job);

    /* USER and project are needed by client visibility filters. */
    return mask | JOB_OUTPUT_USER | JOB_OUTPUT_PROJ_NAME;
}

static int
addJobOutputStringSize(size_t *size, const char *value)
{
    size_t length;

    length = strlen(value ? value : "");
    if (*size > (size_t)INT_MAX - 8
        || length > (size_t)INT_MAX - *size - 8)
        return -1;
    *size += length + 8;
    return 0;
}

static int
packJobOutput(struct jData *jobData, int remain, char **replyBuf,
              int version, const char *outputFields)
{
    struct jobOutputReply reply;
    struct submitReq *bill;
    char fullName[MAXPATHLEN];
    int len;
    int i;

    memset(&reply, 0, sizeof(reply));
    bill = &jobData->shared->jobBill;
    reply.jobId = jobData->jobId;
    reply.fields = jobOutputFieldMask(outputFields);
    reply.userName = jobData->userName ? jobData->userName : "";
    reply.status = (jobData->jStatus & JOB_STAT_UNKWN)
                   ? JOB_STAT_UNKWN
                   : (jobData->jStatus & MASK_INT_JOB_STAT);
    reply.reasons = jobData->newReason;
    reply.queue = jobData->qPtr->queue ? jobData->qPtr->queue : "";
    reply.fromHost = bill->fromHost ? bill->fromHost : "";
    reply.submitTime = bill->submitTime;
    reply.projectName = bill->projectName ? bill->projectName : "";
    reply.cpuTime = jobData->cpuTime > 0
                    ? jobData->cpuTime
                    : jobData->runRusage.utime + jobData->runRusage.stime;
    reply.maxMem = jobData->maxMem;
    reply.avgMem = jobData->avgMem;
    reply.mem = jobData->runRusage.mem;
    reply.swap = jobData->runRusage.swap;
    reply.npids = jobData->runRusage.npids;
    reply.pidInfo = jobData->runRusage.pidInfo;
    reply.startTime = jobData->startTime;
    reply.endTime = jobData->endTime;
    reply.exitStatus = jobData->exitStatus;

    fullJobName_r(jobData, fullName);
    reply.jobName = fullName;
    if (reply.fields & JOB_OUTPUT_EXEC_HOST) {
        reply.numExHosts = jobData->numHostPtr;
        if (reply.numExHosts < 0 || reply.numExHosts > 1000000)
            return -1;
        if (reply.numExHosts > 0) {
            reply.exHosts = my_calloc(reply.numExHosts, sizeof(char *),
                                      "packJobOutput");
            for (i = 0; i < reply.numExHosts; i++) {
                if (!jobData->hPtr || !jobData->hPtr[i]
                    || !jobData->hPtr[i]->host)
                    reply.exHosts[i] = "";
                else
                    reply.exHosts[i] = jobData->hPtr[i]->host;
            }
        }
    }

    len = encodeJobOutput(&reply, remain, replyBuf, version);
    FREEUP(reply.exHosts);
    return len;
}

static int
encodeJobOutput(struct jobOutputReply *reply, int remain, char **replyBuf,
                 int version)
{
    struct LSFHeader hdr;
    XDR xdrs;
    char *buffer;
    int i, len;
    size_t needed = 512;
    if ((reply->fields & JOB_OUTPUT_PIDS)
        && (reply->npids < 0 || reply->npids > 1000000
            || (reply->npids > 0 && !reply->pidInfo))) {
        return -1;
    }
    if (addJobOutputStringSize(&needed, reply->userName) < 0
        || addJobOutputStringSize(&needed, reply->projectName) < 0)
        goto sizeError;
    if (reply->fields & JOB_OUTPUT_QUEUE) {
        if (addJobOutputStringSize(&needed, reply->queue) < 0)
            goto sizeError;
    }
    if (reply->fields & JOB_OUTPUT_FROM_HOST) {
        if (addJobOutputStringSize(&needed, reply->fromHost) < 0)
            goto sizeError;
    }
    if (reply->fields & JOB_OUTPUT_JOB_NAME) {
        if (addJobOutputStringSize(&needed, reply->jobName) < 0)
            goto sizeError;
    }
    if (reply->fields & JOB_OUTPUT_EXEC_HOST) {
        for (i = 0; i < reply->numExHosts; i++) {
            if (addJobOutputStringSize(&needed, reply->exHosts[i]) < 0)
                goto sizeError;
        }
    }
    if ((reply->fields & JOB_OUTPUT_PIDS)
        && (size_t)reply->npids > ((size_t)INT_MAX - needed) / 8)
        goto sizeError;
    if (reply->fields & JOB_OUTPUT_PIDS)
        needed += (size_t)reply->npids * 8;

    len = (int)needed;
    buffer = my_malloc(len, "packJobOutput");
    xdrmem_create(&xdrs, buffer, len, XDR_ENCODE);
    initLSFHeader_(&hdr);
    hdr.reserved = MIN(remain, USHRT_MAX);
    hdr.version = version;
    if (!xdr_encodeMsgVersion(&xdrs, (char *)reply, &hdr,
                       xdr_jobOutputReply, 0, NULL,
                       _VOLCLAVA_VERSION2_3_)) {
        xdr_destroy(&xdrs);
        FREEUP(buffer);
        return -1;
    }

    len = XDR_GETPOS(&xdrs);
    xdr_destroy(&xdrs);
    *replyBuf = buffer;
    return len;

sizeError:
    return -1;
}

/*
 * Transcode a legacy jobInfoReply packet from shared memory (SHM cache)
 * into a compact jobOutputReply packet containing only the requested 'fields'.
 * The SHM cache is trusted daemon data in the legacy jobInfoReply format.
 * Own decoded strings locally; XDR's load/reason scratch arrays remain TLS.
 */
int
transcodeJobOutput(char *packet, int length, int remain, char **output,
                   int version, const char *fields)
{
    struct jobInfoReply job;
    struct submitReq bill;
    struct jobOutputReply compact;
    struct LSFHeader hdr;
    XDR xdrs;
    int result = -1, i;
    memset(&job, 0, sizeof(job));
    memset(&bill, 0, sizeof(bill));
    memset(&compact, 0, sizeof(compact));
    job.jobBill = &bill;
    bill.fromHost = calloc(1, MAXFILENAMELEN + MAXHOSTNAMELEN + 1);
    if (!bill.fromHost) goto cleanup;
    bill.jobFile = calloc(1, MAXFILENAMELEN + MAXHOSTNAMELEN + 1);
    if (!bill.jobFile) goto cleanup;
    bill.inFile = calloc(1, MAXFILENAMELEN + MAXHOSTNAMELEN + 1);
    if (!bill.inFile) goto cleanup;
    bill.outFile = calloc(1, MAXFILENAMELEN + MAXHOSTNAMELEN + 1);
    if (!bill.outFile) goto cleanup;
    bill.errFile = calloc(1, MAXFILENAMELEN + MAXHOSTNAMELEN + 1);
    if (!bill.errFile) goto cleanup;
    bill.inFileSpool = calloc(1, MAXFILENAMELEN + MAXHOSTNAMELEN + 1);
    if (!bill.inFileSpool) goto cleanup;
    bill.commandSpool = calloc(1, MAXFILENAMELEN + MAXHOSTNAMELEN + 1);
    if (!bill.commandSpool) goto cleanup;
    bill.hostSpec = calloc(1, MAXFILENAMELEN + MAXHOSTNAMELEN + 1);
    if (!bill.hostSpec) goto cleanup;
    bill.chkpntDir = calloc(1, MAXFILENAMELEN + MAXHOSTNAMELEN + 1);
    if (!bill.chkpntDir) goto cleanup;
    bill.subHomeDir = calloc(1, MAXFILENAMELEN + MAXHOSTNAMELEN + 1);
    if (!bill.subHomeDir) goto cleanup;
    bill.submitCwd = calloc(1, MAXFILENAMELEN + MAXHOSTNAMELEN + 1);
    if (!bill.submitCwd) goto cleanup;
    bill.cwd = calloc(1, MAXFILENAMELEN + MAXHOSTNAMELEN + 1);
    if (!bill.cwd) goto cleanup;
    job.userName = calloc(1, MAXLSFNAMELEN + 1);
    if (!job.userName) goto cleanup;
    xdrmem_create(&xdrs, packet, length, XDR_DECODE);
    if (!xdr_LSFHeader(&xdrs, &hdr) ||
        !xdr_jobInfoReply(&xdrs, &job, &hdr)) {
        xdr_destroy(&xdrs);
        goto cleanup;
    }
    xdr_destroy(&xdrs);
    compact.fields = jobOutputFieldMask(fields);
    compact.jobId = job.jobId;
    compact.userName = job.userName;
    compact.status = job.status;
    compact.reasons = job.reasons;
    compact.queue = bill.queue;
    compact.fromHost = bill.fromHost;
    compact.numExHosts = job.numToHosts;
    compact.exHosts = job.toHosts;
    compact.jobName = bill.jobName;
    compact.submitTime = bill.submitTime;
    compact.projectName = bill.projectName;
    compact.cpuTime = job.cpuTime > 0 ? job.cpuTime :
                      job.runRusage.utime + job.runRusage.stime;
    compact.maxMem = job.maxMem;
    compact.avgMem = job.avgMem;
    compact.mem = job.runRusage.mem;
    compact.swap = job.runRusage.swap;
    compact.npids = job.runRusage.npids;
    compact.pidInfo = job.runRusage.pidInfo;
    compact.startTime = job.startTime;
    compact.endTime = job.endTime;
    compact.exitStatus = job.exitStatus;
    result = encodeJobOutput(&compact, remain, output, version);
cleanup:
    freeSubmitReq(&bill);
    if (job.toHosts)
        for (i = 0; i < job.numToHosts; i++) free(job.toHosts[i]);
    free(job.toHosts);
    free(job.userName);
    free(job.parentGroup);
    free(job.jName);
    free(job.execHome);
    free(job.execCwd);
    free(job.execUsername);
    free(job.chargedSAAP);
    free(job.mergedResReq);
    free(job.effeResReq);
    free(job.runRusage.pidInfo);
    free(job.runRusage.pgid);
    return result;
}

int
do_jobPeekReq (XDR *xdrs, int chfd, struct sockaddr_in *from, char *hostName,
               struct LSFHeader *reqHdr, struct lsfAuth *auth)
{

    static char             fname[] = "do_jobPeekReq";
    char                    reply_buf[MSGSIZE];
    XDR                     xdrs2;
    struct jobPeekReq       jobPeekReq;
    struct jobPeekReply     jobPeekReply;
    int                     reply;
    int                     cc;
    struct LSFHeader        replyHdr;
    char                   *replyStruct;

    jobPeekReply.outFile = NULL;
    jobPeekReply.pSpoolDir = NULL;
    if (!xdr_jobPeekReq(xdrs, &jobPeekReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_jobPeekReq");
    } else {
        reply = peekJob(&jobPeekReq, &jobPeekReply, auth);
    }

    xdrmem_create(&xdrs2, reply_buf, MSGSIZE, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;
    if (reply == LSBE_NO_ERROR)
        replyStruct = (char *) &jobPeekReply;
    else
        replyStruct = (char *) 0;
    if (!xdr_encodeMsg(&xdrs2, replyStruct, &replyHdr, xdr_jobPeekReply, 0,
                       NULL)) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_encodeMsg");
        xdr_destroy(&xdrs2);
        FREEUP(jobPeekReply.outFile);
        FREEUP(jobPeekReply.pSpoolDir);
        return -1;
    }
    cc = XDR_GETPOS (&xdrs2);
    if ((chanWrite_(chfd, reply_buf, cc)) != cc) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL_M, fname, "chanWrite_");
        xdr_destroy(&xdrs2);
        FREEUP(jobPeekReply.outFile);
        FREEUP(jobPeekReply.pSpoolDir);
        return -1;
    }
    xdr_destroy(&xdrs2);
    FREEUP(jobPeekReply.outFile);
    FREEUP(jobPeekReply.pSpoolDir);
    return 0;

}

int
do_signalReq (XDR *xdrs, int chfd, struct sockaddr_in *from, char *hostName,
              struct LSFHeader *reqHdr, struct lsfAuth *auth)
{
    static char             fname[] = "do_signalReq";
    char                    reply_buf[MSGSIZE];
    XDR                     xdrs2;
    static struct signalReq signalReq;
    int                     reply;
    struct LSFHeader        replyHdr;
    struct jData *jpbw;

    if (!xdr_signalReq(xdrs, &signalReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_signalReq");
        goto Reply;
    }
    signalReq.sigValue = sig_decode(signalReq.sigValue);
    if (signalReq.sigValue == SIG_CHKPNT) {
        if ((jpbw = getJobData(signalReq.jobId)) == NULL) {
            reply = LSBE_NO_JOB;
        } else {
            reply = signalJob(&signalReq, auth);
        }
    } else {
        reply = signalJob(&signalReq, auth);
    }

Reply:
    xdrmem_create(&xdrs2, reply_buf, MSGSIZE, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;

    if (!xdr_encodeMsg(&xdrs2, (char *) NULL, &replyHdr, xdr_int, 0, NULL)) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_encodeMsg");
        xdr_destroy(&xdrs2);
        return -1;
    }
    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL_M, fname, "b_write_fix");
        xdr_destroy(&xdrs2);
        return -1;
    }
    xdr_destroy(&xdrs2);
    return 0;

}

int
do_jobMsg(struct bucket *bucket,
          XDR *xdrs,
          int chfd,
          struct sockaddr_in * from,
          char *hostName,
          struct LSFHeader * reqHdr,
          struct lsfAuth * auth)
{
    static char             fname[] = "do_jobMsg";
    char                    reply_buf[MSGSIZE];
    XDR                     xdrs2;
    int                     reply;
    struct LSFHeader        sndhdr;
    struct LSFHeader        replyHdr;
    struct jData           *jpbw;
    struct bucket          *msgq;
    struct Buffer          *buf = bucket->storage;
    LSBMSG_DECL(header, jmsg);

    LSBMSG_INIT(header, jmsg);

    if (logclass & (LC_TRACE | LC_SIGNAL))
        ls_syslog(LOG_DEBUG1, "%s: Entering this routine ...", fname);

    if (!xdr_lsbMsg(xdrs, &jmsg, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_lsbMsg");
        goto Reply;
    }


    jmsg.header->msgId = msgcnt;
    msgcnt++;


    LSBMSG_CACHE_BUFFER(bucket, jmsg);

    initLSFHeader_(&sndhdr);
    sndhdr.opCode = BATCH_JOB_MSG;
    xdrmem_create(&bucket->xdrs, buf->data, buf->len, XDR_ENCODE);

    if (! xdr_encodeMsg(&bucket->xdrs, (char *)&jmsg,
                        &sndhdr, xdr_lsbMsg, 0, NULL)) {

        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_encodeMsg");
        goto Reply;
    }
    xdr_destroy(&bucket->xdrs);
    xdrmem_create(&bucket->xdrs, buf->data, buf->len, XDR_DECODE);


    if ((jpbw = getJobData(jmsg.header->jobId)) == NULL) {
        reply = LSBE_NO_JOB;
        goto Reply;
    }

    if (IS_PEND (jpbw->jStatus)) {
        reply = LSBE_NOT_STARTED;
        goto Reply;
    }

    log_jobmsg(jpbw, &jmsg, jmsg.header->usrId);


    msgq = jpbw->hPtr[0]->msgq[MSG_STAT_QUEUED];
    eventPending = TRUE;

    if (logclass & (LC_SIGNAL))
        ls_syslog(LOG_DEBUG2, "%s: A message for job %s; eP=%d",
                  fname, lsb_jobid2str(jpbw->jobId), eventPending);

    QUEUE_APPEND(bucket, msgq);
    bucket->storage->stashed = TRUE;
    reply = LSBE_NO_ERROR;

Reply:
    xdrmem_create(&xdrs2, reply_buf, MSGSIZE, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;

    if (!xdr_encodeMsg(&xdrs2, (char *) NULL, &replyHdr, xdr_int, 0, NULL)) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_encodeMsg");
        xdr_destroy(&xdrs2);
        return -1;
    }
    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL_M, fname, "b_write_fix");
        xdr_destroy(&xdrs2);
        return -1;
    }
    xdr_destroy(&xdrs2);
    return 0;

}


int
do_migReq (XDR *xdrs, int chfd, struct sockaddr_in *from, char *hostName,
           struct LSFHeader *reqHdr, struct lsfAuth *auth)
{
    static char             fname[] = "do_migReq";
    char                    reply_buf[MSGSIZE];
    XDR                     xdrs2;
    struct migReq           migReq;
    struct submitMbdReply   migReply;
    int                     reply;
    struct LSFHeader        replyHdr;
    char                   *replyStruct;
    int                     i;

    migReply.jobId = 0;
    migReply.badReqIndx = 0;
    migReply.queue = "";
    migReply.badJobName = "";
    migReply.pendLimitReason = "";

    if (!xdr_migReq(xdrs, &migReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_migReq");
        migReq.numAskedHosts = 0;
        goto Reply;
    }
    reply = migJob(&migReq, &migReply, auth);

Reply:
    if (migReq.numAskedHosts) {
        for (i = 0; i < migReq.numAskedHosts; i++)
            free(migReq.askedHosts[i]);
        free(migReq.askedHosts);
    }
    xdrmem_create(&xdrs2, reply_buf, MSGSIZE, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;
    if (reply != LSBE_NO_ERROR)
        replyStruct = (char *) &migReply;
    else {
        replyStruct = (char *) 0;
    }
    if (!xdr_encodeMsg(&xdrs2, replyStruct, &replyHdr, xdr_submitMbdReply, 0,
                       NULL)) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_encodeMsg");
        xdr_destroy(&xdrs2);
        return -1;
    }
    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL_M, fname, "b_write_fix");
        xdr_destroy(&xdrs2);
        return -1;
    }
    xdr_destroy(&xdrs2);
    return 0;

}

int
do_statusReq(XDR * xdrs, int chfd, struct sockaddr_in * from, int *schedule,
             struct LSFHeader * reqHdr)
{
    static char             fname[] = "do_statusReq()";
    char                    reply_buf[MSGSIZE];
    XDR                     xdrs2;
    struct statusReq        statusReq;
    int                     reply;
    struct hData           *hData;
    struct hostent         *hp;
    struct LSFHeader        replyHdr;

    if (!portok(from)) {
        ls_syslog(LOG_ERR, "\
%s: Received status report from bad port %s",
                  __func__, sockAdd2Str_(from));
        if (reqHdr->opCode != BATCH_RUSAGE_JOB)
            errorBack(chfd, LSBE_PORT, from);
        return -1;
    }
    hp = Gethostbyaddr_(&from->sin_addr.s_addr,
                        sizeof(in_addr_t),
                        AF_INET);
    if (hp == NULL) {
        ls_syslog(LOG_ERR, "\
%s: gethostbyaddr() failed %s", __func__,
                  sockAdd2Str_(from));
        if (reqHdr->opCode != BATCH_RUSAGE_JOB)
            errorBack(chfd, LSBE_BAD_HOST, from);
        return (-1);
    }

    if (!xdr_statusReq(xdrs, &statusReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_statusReq");
    } else {
        switch(reqHdr->opCode) {
            case BATCH_STATUS_MSG_ACK:
                reply = statusMsgAck(&statusReq);
                break;
            case BATCH_STATUS_JOB:
                reply = statusJob(&statusReq, hp, schedule);
                break;
            case BATCH_RUSAGE_JOB:
                reply = rusageJob(&statusReq, hp);
                break;
            default:
                ls_syslog(LOG_ERR, _i18n_msg_get(ls_catd , NL_SETN, 7827,
                                                 "%s: Unknown request %d"),  /* catgets 7827 */
                          fname,
                          reqHdr->opCode);
                reply = LSBE_PROTOCOL;
        }
    }

    xdr_lsffree(xdr_statusReq, (char *) &statusReq, reqHdr);

    if (reqHdr->opCode == BATCH_RUSAGE_JOB) {
        if (reply == LSBE_NO_ERROR)
            return 0;
        return (-1);
    }

    xdrmem_create(&xdrs2, reply_buf, MSGSIZE, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;
    replyHdr.length = 0;
    if (!xdr_LSFHeader(&xdrs2, &replyHdr)) {
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL, fname, "xdr_LSFHeader",
                  reply);
        xdr_destroy(&xdrs2);
        return -1;
    }
    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL_M, fname, "b_write_fix");
        xdr_destroy(&xdrs2);
        return -1;
    }
    xdr_destroy(&xdrs2);

    if ((hData = getHostData(hp->h_name)) != NULL)
        hStatChange(hData, 0);

    return 0;

}

int
do_chunkStatusReq(XDR * xdrs, int chfd, struct sockaddr_in * from,
                  int *schedule, struct LSFHeader * reqHdr)
{
    static char             fname[] = "do_chunkStatusReq()";
    char                    reply_buf[MSGSIZE];
    XDR                     xdrs2;
    struct chunkStatusReq   chunkStatusReq;
    int                     reply;
    struct hData           *hData;
    struct hostent         *hp;
    struct LSFHeader        replyHdr;
    int i = 0;

    if (!portok(from)) {
        ls_syslog(LOG_ERR, "\
%s: Received status report from bad port %s",
                  __func__, sockAdd2Str_(from));
        errorBack(chfd, LSBE_PORT, from);
        return -1;
    }
    hp = Gethostbyaddr_(&from->sin_addr.s_addr,
                        sizeof(in_addr_t),
                        AF_INET);
    if (hp == NULL) {
        ls_syslog(LOG_ERR, "\
%s: gethostbyaddr() failed %s", __func__,
                  sockAdd2Str_(from));

        ls_syslog(LOG_ERR, I18N_FUNC_S_FAIL_MM, fname, "getHostEntryByAddr_",
                  sockAdd2Str_(from));
        errorBack(chfd, LSBE_BAD_HOST, from);
        return (-1);
    }

    if (!xdr_chunkStatusReq(xdrs, &chunkStatusReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_chunkStatusReq");
    } else {

        for (i=0; i<chunkStatusReq.numStatusReqs; i++) {

            statusJob(chunkStatusReq.statusReqs[i], hp, schedule);
        }

        reply = LSBE_NO_ERROR;
    }

    xdr_lsffree(xdr_chunkStatusReq, (char *) &chunkStatusReq, reqHdr);

    xdrmem_create(&xdrs2, reply_buf, MSGSIZE, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;
    replyHdr.length = 0;
    if (!xdr_LSFHeader(&xdrs2, &replyHdr)) {
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL, fname, "xdr_LSFHeader",
                  reply);
        xdr_destroy(&xdrs2);
        return -1;
    }
    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL_M, fname, "b_write_fix");
        xdr_destroy(&xdrs2);
        return -1;
    }
    xdr_destroy(&xdrs2);

    if ((hData = getHostData(hp->h_name)) != NULL)
        hStatChange(hData, 0);

    return 0;

}


int
do_restartReq(XDR * xdrs, int chfd, struct sockaddr_in * from,
              struct LSFHeader * reqHdr)
{
    static char             fname[] = "do_restartReq()";
    char                   *reply_buf;
    XDR                     xdrs2;
    int                     buflen;
    struct LSFHeader        replyHdr;
    int                     reply;
    struct sbdPackage       sbdPackage;
    int                     cc;
    struct hostent *hp;
    struct hData           *hData;
    int                    i;

    if (!portok(from)) {
        ls_syslog(LOG_ERR, "\
%s: Received request from bad port %s",
                  __func__, sockAdd2Str_(from));
        errorBack(chfd, LSBE_PORT, from);
        return -1;
    }

    hp = Gethostbyaddr_(&from->sin_addr.s_addr,
                        sizeof(in_addr_t),
                        AF_INET);
    if (hp == NULL) {
        ls_syslog(LOG_ERR, "\
%s: gethostbyaddr() failed %s", __func__,
                  sockAdd2Str_(from));
        errorBack(chfd, LSBE_BAD_HOST, from);
        return (-1);
    }

    if ((hData = getHostData(hp->h_name)) == NULL) {
        /* For example a migrant host that knows who
         * is the master but MBD did not configure it
         * yet. In this case sbatchd has to retry.
         */
        ls_syslog(LOG_ERR, "\
%s: Got registration request from unknown host %s at %s",
                  __func__, hp->h_name, sockAdd2Str_(from));
        errorBack(chfd, LSBE_BAD_HOST, from);
        return (-1);
    }
    hStatChange(hData, 0);

    if ((sbdPackage.numJobs = countNumSpecs(hData)) > 0)
        sbdPackage.jobs = my_calloc(sbdPackage.numJobs,
                                    sizeof(struct jobSpecs),
                                    __func__);
    else
        sbdPackage.jobs = NULL;
    buflen = sbatchdJobs(&sbdPackage, hData);
    reply = LSBE_NO_ERROR;

    reply_buf = (char *) my_malloc(buflen, "do_restartReq");
    xdrmem_create(&xdrs2, reply_buf, buflen, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;
    if (!xdr_encodeMsg(&xdrs2, (char *) &sbdPackage, &replyHdr,
                       xdr_sbdPackage, 0, NULL)) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_encodeMsg");
        xdr_destroy(&xdrs2);
        free(reply_buf);
        for (i = 0; i < sbdPackage.nAdmins; i++)
            FREEUP(sbdPackage.admins[i]);
        FREEUP(sbdPackage.admins);
        for (cc = 0; cc < sbdPackage.numJobs; cc++)
            freeJobSpecs(&sbdPackage.jobs[cc]);
        if (sbdPackage.jobs)
            free(sbdPackage.jobs);
        return -1;
    }
    cc = XDR_GETPOS(&xdrs2);
    if (chanWrite_(chfd, reply_buf, cc) <= 0)
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M, fname, "chanWrite_",
                  cc);

    free(reply_buf);
    xdr_destroy(&xdrs2);
    for (i = 0; i < sbdPackage.nAdmins; i++)
        FREEUP(sbdPackage.admins[i]);
    FREEUP(sbdPackage.admins);
    for (cc = 0; cc < sbdPackage.numJobs; cc++)
        freeJobSpecs(&sbdPackage.jobs[cc]);
    if (sbdPackage.jobs)
        free(sbdPackage.jobs);
    return 0;

}

int
do_hostInfoReq(XDR *xdrs,
               int chfd,
               struct sockaddr_in *from,
               struct LSFHeader *reqHdr)
{
    char *reply_buf;
    XDR xdrs2;
    struct LSFHeader replyHdr;
    char *replyStruct;
    int count;
    int reply;
    struct infoReq hostsReq;
    struct hostDataReply hostsReply;

    replyStruct = NULL;
    memset(&hostsReply, 0, sizeof(struct hostDataReply));
    memset(&hostsReq, 0, sizeof(struct infoReq));

    if (!xdr_infoReq(xdrs, &hostsReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, "\
	%s: failed decode request from %s", __func__, sockAdd2Str_(from));
        count = 100;
    } else {
        if ((logclass & (LC_TRACE | LC_COMM))
            && hostsReq.outputFields != NULL
            && hostsReq.outputFields[0] != '\0') {
            ls_syslog(LOG_DEBUG, "%s: custom output fields: %s",
                      __func__, hostsReq.outputFields);
        }

        reply = checkHosts(&hostsReq, &hostsReply);

        projectHostDataReply(&hostsReply, hostsReq.outputFields);
        /* Host identity is needed by sorting and duplicate-host filtering. */
        hostsReply.outputMask = OUTPUT_MASK(hostsReq.outputFields, host) | 1ULL;

        count = hostsReply.numHosts * (sizeof(struct hostInfoEnt)
                                       + MAXLINELEN*2 + MAXHOSTNAMELEN
                                       + hostsReply.nIdx * 4 * sizeof(float)) + 100;
    }

    reply_buf = my_calloc(count, sizeof(char), __func__);
    xdrmem_create(&xdrs2, reply_buf, count, XDR_ENCODE);

    xdr_lsffree(xdr_infoReq, (char *)&hostsReq, reqHdr);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;
    if (reply == LSBE_NO_ERROR || reply == LSBE_BAD_HOST)
        replyStruct = (char *) &hostsReply;

    if (!xdr_encodeMsgVersion(&xdrs2,
                       replyStruct,
                       &replyHdr,
                       reqHdr->opCode == BATCH_OUTPUT
                       ? xdr_hostOutputReply : xdr_hostDataReply,
                       0,
                       NULL, reqHdr->opCode == BATCH_OUTPUT
                       ? _VOLCLAVA_VERSION2_3_ : VOLCLAVA_VERSION)) {
        ls_syslog(LOG_ERR, "\
%s: failed encode %dbytes reply to %s", __func__,
                  XDR_GETPOS(&xdrs2), sockAdd2Str_(from));
        FREEUP(hostsReply.hosts);
        FREEUP(reply_buf);
        xdr_destroy(&xdrs2);
        return -1;
    }

    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, "\
%s: failed encode %dbytes reply to %s", __func__,
                  XDR_GETPOS(&xdrs2), sockAdd2Str_(from));

        xdr_destroy(&xdrs2);
        FREEUP(hostsReply.hosts);
        FREEUP(reply_buf);
        return -1;
    }

    FREEUP(hostsReply.hosts);
    xdr_destroy(&xdrs2);
    FREEUP(reply_buf);

    return 0;
}

int
do_userInfoReq(XDR * xdrs,
               int chfd,
               struct sockaddr_in *from,
               struct LSFHeader * reqHdr)
{
    char *reply_buf;
    XDR xdrs2;
    int reply;
    struct LSFHeader hdr;
    char *replyStruct;
    int count;
    struct infoReq userInfoReq;
    struct userInfoReply userInfoReply;

    memset(&userInfoReply, 0, sizeof(struct userInfoReply));

    if (! xdr_infoReq(xdrs, &userInfoReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, "\
%s: failed decoding userInfoReq from %s %M", __func__,
                  sockAdd2Str_(from));
    } else {

        count = userInfoReq.numNames == 0 ? uDataList.numEnts
            : userInfoReq.numNames;
        userInfoReply.users = my_calloc(count,
                                        sizeof(struct userInfoEnt),
                                        __func__);
        reply = checkUsers(&userInfoReq, &userInfoReply);
    }

    count = userInfoReply.numUsers * (sizeof(struct userInfoEnt)
                                      + MAX_LSB_NAME_LEN) + 100;

    reply_buf = my_calloc(count, sizeof(char), __func__);
    xdrmem_create(&xdrs2, reply_buf, count, XDR_ENCODE);

    initLSFHeader_(&hdr);

    hdr.opCode = reply;

    /*
     * userInfoReq must stay alive until the reply is encoded:
     * checkUsers() points the entries of users unknown to mbatchd at
     * userInfoReq.names[], so freeing it here printed garbage.
     */
    if (reply == LSBE_NO_ERROR
        || reply == LSBE_BAD_USER)
        replyStruct = (char *)&userInfoReply;
    else
        replyStruct = NULL;

    if (!xdr_encodeMsg(&xdrs2,
                       replyStruct,
                       &hdr,
                       xdr_userInfoReply,
                       0,
                       NULL)) {
        ls_syslog(LOG_ERR, "\
%s: xdr_encodeMsg() to %s failed", __func__, sockAdd2Str_(from));

        xdr_destroy(&xdrs2);
        FREEUP(reply_buf);
        FREEUP (userInfoReply.users );
        xdr_lsffree(xdr_infoReq, (char *)&userInfoReq, reqHdr);
        return -1;
    }

    xdr_lsffree(xdr_infoReq, (char *)&userInfoReq, reqHdr);

    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, "\
%s: chanWrite_() %dbytes to %s failed", __func__,
                  XDR_GETPOS(&xdrs2), sockAdd2Str_(from));
        xdr_destroy(&xdrs2);
        FREEUP(reply_buf);
        FREEUP(userInfoReply.users);
        return -1;
    }

    xdr_destroy(&xdrs2);
    FREEUP(reply_buf);
    FREEUP(userInfoReply.users);
    return 0;
}

int
do_queueInfoReq(XDR *xdrs,
                int chfd,
                struct sockaddr_in *from,
                struct LSFHeader *reqHdr)
{
    XDR xdrs2;
    struct infoReq qInfoReq;
    struct queueInfoReply qInfoReply;
    int reply;
    char *reply_buf;
    int len;
    struct LSFHeader hdr;
    char *replyStruct;

    /* initialize so valgrind won't complain, this is
     * not strictly necessary but we like clean
     * valgrind output.
     */
    memset(&qInfoReply, 0, sizeof(struct queueInfoReply));
    memset(&qInfoReq, 0, sizeof(struct infoReq));

    qInfoReply.numQueues = 0;
    qInfoReply.queues = my_calloc(numofqueues,
                                  sizeof(struct queueInfoEnt),
                                  __func__);

    if (! xdr_infoReq (xdrs, &qInfoReq, reqHdr)) {
        ls_syslog(LOG_ERR, "\
%s: failed decode data from %s", __func__, sockAdd2Str_(from));
        reply = LSBE_XDR;
        len =  100; /* ? */
    } else {
        if ((logclass & (LC_TRACE | LC_COMM))
            && qInfoReq.outputFields != NULL
            && qInfoReq.outputFields[0] != '\0') {
            ls_syslog(LOG_DEBUG, "%s: custom output fields: %s",
                      __func__, qInfoReq.outputFields);
        }
        reply = checkQueues(&qInfoReq, &qInfoReply);
        projectQueueInfoReply(&qInfoReply, qInfoReq.outputFields);
        qInfoReply.outputMask = OUTPUT_MASK(qInfoReq.outputFields, queue) | 1ULL;
        len = sizeof(struct LSFHeader);
        len += xdrsize_QueueInfoReply(&qInfoReply);
        if (reqHdr->opCode == BATCH_OUTPUT) len += 8;
    }

    /* allocate memory for encoding the message
     */
    reply_buf = my_calloc(len, sizeof(char), __func__);
    xdrmem_create(&xdrs2, reply_buf, len, XDR_ENCODE);

    xdr_lsffree(xdr_infoReq, (char *)&qInfoReq, reqHdr);
    /* always init the header
     * valgrind will complain about
     * Syscall param write(buf) points to uninitialised byte(s)
     * if you don't
     */
    initLSFHeader_(&hdr);
    hdr.opCode = reply;
    if (reply == LSBE_NO_ERROR
        || reply == LSBE_BAD_QUEUE)
        replyStruct = (char *)&qInfoReply;
    else
        replyStruct = NULL;

    if (! xdr_encodeMsgVersion(&xdrs2,
                        replyStruct,
                        &hdr,
                        reqHdr->opCode == BATCH_OUTPUT
                        ? xdr_queueOutputReply : xdr_queueInfoReply,
                        0,
                        NULL, reqHdr->opCode == BATCH_OUTPUT
                       ? _VOLCLAVA_VERSION2_3_ : VOLCLAVA_VERSION)) {
        ls_syslog(LOG_ERR, "\
%s: failed encode data to %s", __func__, sockAdd2Str_(from));
        freeQueueInfoReply(&qInfoReply, replyStruct);
        FREEUP(reply_buf);
        xdr_destroy(&xdrs2);
        return -1;
    }

    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, "\
%s: failed write() %d bytes to %s", __func__,
                  XDR_GETPOS(&xdrs2), sockAdd2Str_(from));
        freeQueueInfoReply(&qInfoReply, replyStruct);
        FREEUP(reply_buf);
        xdr_destroy(&xdrs2);
        return -1;
    }

    freeQueueInfoReply(&qInfoReply, replyStruct);
    FREEUP(reply_buf);
    xdr_destroy(&xdrs2);
    return 0;
}

int
do_groupInfoReq(XDR *xdrs,
                int chfd,
                struct sockaddr_in *from,
                struct LSFHeader *reqHdr)
{
    struct infoReq          groupInfoReq;
    char *                  reply_buf;
    XDR                     xdrs2;
    int                     reply;
    int                     len;
    struct LSFHeader        hdr;
    char *                  replyStruct;
    struct groupInfoReply   groupInfoReply;

    memset(&groupInfoReply, 0, sizeof(struct groupInfoReply));

    if (! xdr_infoReq(xdrs, &groupInfoReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, "\
%s: failed decode data from %s", __func__, sockAdd2Str_(from));
    }

    if (groupInfoReq.options & HOST_GRP) {

        if (numofhgroups == 0) {
            reply = LSBE_NO_HOST_GROUP;
        } else {
            groupInfoReply.groups = (struct groupInfoEnt *)
                my_calloc(numofhgroups,
                          sizeof(struct groupInfoEnt),
                          "do_groupInfoReq");

            reply = checkGroups(&groupInfoReq, &groupInfoReply);

        }
    } else {
        if (numofugroups == 0) {
            reply = LSBE_NO_USER_GROUP;
        } else {
            reply = checkGroups(&groupInfoReq, &groupInfoReply);
        }
    }

    len =  sizeofGroupInfoReply(&groupInfoReply);
    len += ALIGNWORD_(sizeof(struct LSFHeader));
    xdr_lsffree(xdr_infoReq, (char *)&groupInfoReq, reqHdr);

    reply_buf = my_calloc(len, sizeof(char), "do_groupInfoReq");
    xdrmem_create(&xdrs2, reply_buf, len, XDR_ENCODE);

    initLSFHeader_(&hdr);
    hdr.opCode = reply;

    if (reply == LSBE_NO_ERROR || reply == LSBE_BAD_GROUP)
        replyStruct = (char *) &groupInfoReply;
    else
        replyStruct = NULL;

    if (!xdr_encodeMsg(&xdrs2,
                       replyStruct,
                       &hdr,
                       xdr_groupInfoReply,
                       0,
                       NULL)) {
        ls_syslog(LOG_ERR, "\
%s: failed encode data to %s", __func__, sockAdd2Str_(from));
        FREEUP(reply_buf);
        xdr_destroy (&xdrs2);
        freeGroupInfoReply(&groupInfoReply);
        return -1;
    }

    if ((chanWrite_(chfd,
                    reply_buf,
                    XDR_GETPOS(&xdrs2))) <= 0) {
        ls_syslog(LOG_ERR, "\
%s: failed write() %d bytes to %s", __func__,
                  XDR_GETPOS(&xdrs2), sockAdd2Str_(from));
        FREEUP(reply_buf);
        xdr_destroy(&xdrs2);
        freeGroupInfoReply(&groupInfoReply);
        return -1;
    }

    FREEUP (reply_buf);
    xdr_destroy (&xdrs2);
    freeGroupInfoReply(&groupInfoReply);
    return 0;
}

int
do_paramInfoReq(XDR * xdrs, int chfd, struct sockaddr_in * from,
                struct LSFHeader * reqHdr)
{
    static char             fname[] = "do_paramInfoReq()";
    char                   *reply_buf;
    XDR                     xdrs2;
    int                     reply;
    struct LSFHeader        replyHdr;
    char                   *replyStruct;
    int                     count, jobSpoolDirLen;
    struct infoReq          infoReq;
    struct parameterInfo    paramInfo;

    if (!xdr_infoReq(xdrs, &infoReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_infoReq");
    } else {
        checkParams(&infoReq, &paramInfo);
    }
    reply = LSBE_NO_ERROR;

    if (paramInfo.pjobSpoolDir != NULL) {
        jobSpoolDirLen = strlen(paramInfo.pjobSpoolDir);
    } else {
        jobSpoolDirLen = 4;
    }



    count = sizeof(struct parameterInfo) + strlen(paramInfo.defaultQueues)
        + strlen(paramInfo.defaultHostSpec)
        + strlen(paramInfo.defaultProject) + 100 + jobSpoolDirLen
        + strlen(paramInfo.defaultJobCwd);
    xdr_lsffree(xdr_infoReq, (char *)&infoReq, reqHdr);

    reply_buf = (char *) my_malloc(count, "do_paramInfoReq");
    xdrmem_create(&xdrs2, reply_buf, count, XDR_ENCODE);

    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;
    replyStruct = (char *) &paramInfo;
    if (!xdr_encodeMsg(&xdrs2, replyStruct, &replyHdr, xdr_parameterInfo,
                       0, NULL)) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_encodeMsg");
        xdr_destroy(&xdrs2);
        FREEUP(reply_buf);
        return -1;
    }

    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M, fname, "chanWrite_",
                  XDR_GETPOS(&xdrs2));
        xdr_destroy(&xdrs2);
        FREEUP (reply_buf);
        return -1;
    }
    xdr_destroy(&xdrs2);
    FREEUP(reply_buf);
    return 0;
}

int
do_queueControlReq(XDR *xdrs, int chfd, struct sockaddr_in *from,
                   char *hostName, struct LSFHeader *reqHdr, struct lsfAuth *auth)
{
    static char             fname[] = "do_queueControlReq()";
    struct controlReq       bqcReq;
    char                    reply_buf[MSGSIZE];
    XDR                     xdrs2;
    int                     reply;
    struct LSFHeader        replyHdr;

    if (!xdr_controlReq(xdrs, &bqcReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_controlReq");
    } else {
        reply = ctrlQueue(&bqcReq, auth);
    }

    xdrmem_create(&xdrs2, reply_buf, MSGSIZE, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;
    replyHdr.length = 0;
    if (!xdr_LSFHeader(&xdrs2, &replyHdr)) {
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M, fname, "xdr_LSFHeader",
                  reply);
        xdr_destroy(&xdrs2);
        return -1;
    }
    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M, fname, "chanWrite_",
                  XDR_GETPOS(&xdrs2));
        xdr_destroy(&xdrs2);
        return -1;
    }
    xdr_destroy(&xdrs2);
    return 0;

}

int
do_mbdShutDown (XDR * xdrs, int s, struct sockaddr_in * from, char *hostName,
                struct LSFHeader * reqHdr)
{
    static char             fname[] = "do_mbdShutDown()";
    char                    reply_buf[MSGSIZE];
    XDR                     xdrs2;
    struct LSFHeader        replyHdr;

    xdrmem_create(&xdrs2, reply_buf, MSGSIZE, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = LSBE_NO_ERROR;
    replyHdr.length = 0;
    if (!xdr_LSFHeader(&xdrs2, &replyHdr)) {
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M, fname, "xdr_LSFHeader",
                  replyHdr.opCode);
    }
    if (b_write_fix(s, reply_buf, XDR_GETPOS(&xdrs2)) <= 0)
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M, fname, "b_write_fix",
                  XDR_GETPOS(&xdrs2));
    xdr_destroy(&xdrs2);
    millisleep_(3000);
    mbdDie(MASTER_RECONFIG);
    return 0;

}

int
do_reconfigReq(XDR *xdrs,
               int chfd,
               struct sockaddr_in *from,
               char *hostName,
               struct LSFHeader *reqHdr)
{
    char reply_buf[MSGSIZE];
    XDR xdrs2;
    struct LSFHeader replyHdr;

    if (!xdr_controlReq(xdrs, &mbdCtrlReq, reqHdr)) {
        memset(&mbdCtrlReq, 0, sizeof(struct controlReq));
        ls_syslog(LOG_WARNING, "%s: %s failed to decode comments on reconfig/mbdrestart", __func__, "xdr_controlReq");
    }     

    xdrmem_create(&xdrs2, reply_buf, MSGSIZE, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = LSBE_NO_ERROR;
    replyHdr.length = 0;

    if (!xdr_LSFHeader(&xdrs2, &replyHdr)) {
        ls_syslog(LOG_ERR, "\
%s: decode header for operation %d from %s failed",
                  __func__, replyHdr.opCode, sockAdd2Str_(from));
    }

    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, "\
%s: chanWrite() %dbytes failed %m", __func__, XDR_GETPOS(&xdrs2));
    }

    xdr_destroy(&xdrs2);
    /* openlava 20 force restart
     */
    reqHdr->reserved = MBD_RESTART;

    if (reqHdr->reserved == MBD_RESTART ) {
        ls_syslog(LOG_INFO, "%s: restart a new mbatchd", __func__);
        millisleep_(3000);
        mbdDie(MASTER_RECONFIG);
    }

    return 0;
}

int
do_hostControlReq (XDR *xdrs, int chfd, struct sockaddr_in *from, char *hostName,
                   struct LSFHeader *reqHdr, struct lsfAuth *auth)
{
    static char             fname[] = "do_hostControlReq()";
    struct controlReq       hostControlReq;
    char                    reply_buf[MSGSIZE];
    XDR                     xdrs2;
    int                     reply;
    struct hData           *hData;
    struct LSFHeader        replyHdr;

    if (!xdr_controlReq(xdrs, &hostControlReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_controlReq");
        goto checkout;
    }
    hData = getHostData(hostControlReq.name);
    if (hData == NULL)
        reply = LSBE_BAD_HOST;
    else
        reply = ctrlHost(&hostControlReq, hData, auth);

checkout:
    xdrmem_create(&xdrs2, reply_buf, MSGSIZE, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;
    replyHdr.length = 0;
    if (!xdr_LSFHeader(&xdrs2, &replyHdr)) {
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M, fname, "xdr_LSFHeader",
                  reply);
    }
    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0)
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M, fname, "chanWrite_",
                  XDR_GETPOS(&xdrs2));
    xdr_destroy(&xdrs2);
    return 0;

}

int
do_jobSwitchReq (XDR *xdrs, int chfd, struct sockaddr_in *from, char *hostName,
                 struct LSFHeader *reqHdr, struct lsfAuth *auth)
{
    static char             fname[] = "do_jobSwitchReq()";
    char                    reply_buf[MSGSIZE];
    XDR                     xdrs2;
    struct jobSwitchReq     jobSwitchReq;
    int                     reply;
    struct LSFHeader        replyHdr;

    if (!xdr_jobSwitchReq(xdrs, &jobSwitchReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_jobSwitchReq");
    } else {
        reply = switchJobArray(&jobSwitchReq, auth);
    }
    xdrmem_create(&xdrs2, reply_buf, MSGSIZE, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;
    replyHdr.length = 0;
    if (!xdr_LSFHeader(&xdrs2, &replyHdr)) {
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M, fname, "xdr_LSFHeader",
                  reply);
        xdr_destroy(&xdrs2);
        return -1;
    }
    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M, fname, "chanWrite_",
                  XDR_GETPOS(&xdrs2));
        xdr_destroy(&xdrs2);
        return -1;
    }
    xdr_destroy(&xdrs2);
    return 0;
}

int
do_jobMoveReq (XDR *xdrs, int chfd, struct sockaddr_in *from, char *hostName,
               struct LSFHeader *reqHdr, struct lsfAuth *auth)
{
    static char             fname[] = "do_jobMoveReq()";
    char                    reply_buf[MSGSIZE];
    XDR                     xdrs2;
    struct jobMoveReq       jobMoveReq;
    int                     reply;
    struct LSFHeader        replyHdr;
    char                   *replyStruct;

    if (!xdr_jobMoveReq(xdrs, &jobMoveReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_jobMoveReq");
    } else {
        reply = moveJobArray(&jobMoveReq, TRUE, auth);
    }
    xdrmem_create(&xdrs2, reply_buf, MSGSIZE, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;
    if (reply == LSBE_NO_ERROR)
        replyStruct = (char *) &jobMoveReq;
    else {
        replyStruct = (char *) 0;
    }
    if (!xdr_encodeMsg(&xdrs2, replyStruct, &replyHdr, xdr_jobMoveReq, 0,
                       NULL)) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_encodeMsg");
        xdr_destroy(&xdrs2);
        return -1;
    }
    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M, fname, "chanWrite_",
                  XDR_GETPOS(&xdrs2));
        xdr_destroy(&xdrs2);
        return -1;
    }
    xdr_destroy(&xdrs2);
    return 0;

}

int
do_modifyReq(XDR * xdrs, int s, struct sockaddr_in * from, char *hostName,
             struct LSFHeader * reqHdr, struct lsfAuth * auth)
{
    static char             fname[] = "do_modifyReq()";
    static struct submitMbdReply submitReply;
    static int              first = TRUE;
    static struct modifyReq modifyReq;
    int                     reply;


    initSubmit(&first, &(modifyReq.submitReq), &submitReply);


    if (!xdr_modifyReq(xdrs, &modifyReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_modifyReq");
        goto sendback;
    }


    if (!(modifyReq.submitReq.options & SUB_RLIMIT_UNIT_IS_KB)) {
        convertRLimit(modifyReq.submitReq.rLimits, 1);
    }

    reply = modifyJob(&modifyReq, &submitReply, auth);
sendback:
    if (sendBack(reply, &modifyReq.submitReq, &submitReply, s) < 0)
        return (-1);
    return (0);

}

static void
initSubmit(int *first, struct submitReq *subReq,
           struct submitMbdReply *submitReply)
{
    static char             fname[] = "initSubmit";


    if (*first == TRUE) {

        subReq->fromHost = (char *) my_malloc(MAXHOSTNAMELEN, fname);
        subReq->jobFile = (char *) my_malloc(MAXFILENAMELEN, fname);
        subReq->inFile = (char *) my_malloc(MAXFILENAMELEN, fname);
        subReq->outFile = (char *) my_malloc(MAXFILENAMELEN, fname);
        subReq->errFile = (char *) my_malloc(MAXFILENAMELEN, fname);
        subReq->inFileSpool = (char *) my_malloc(MAXFILENAMELEN, fname);
        subReq->commandSpool = (char *) my_malloc(MAXFILENAMELEN, fname);
        subReq->cwd = (char *) my_malloc(MAXFILENAMELEN, fname);
        subReq->subHomeDir = (char *) my_malloc(MAXFILENAMELEN, fname);
        subReq->submitCwd = (char *) my_malloc(MAXFILENAMELEN, fname);
        subReq->chkpntDir = (char *) my_malloc(MAXFILENAMELEN, fname);
        subReq->hostSpec = (char *) my_malloc(MAXHOSTNAMELEN, fname);
        submitReply->badJobName = (char *) my_malloc(MAX_CMD_DESC_LEN, fname);
        submitReply->pendLimitReason = (char *) my_malloc(MAX_CMD_DESC_LEN, fname);
        *first = FALSE;
    } else {
        FREEUP(subReq->chkpntDir);
        FREEUP(submitReply->badJobName);
        FREEUP(submitReply->pendLimitReason);
        subReq->chkpntDir = (char *) my_malloc(MAXFILENAMELEN, fname);
        submitReply->badJobName = (char *) my_malloc(MAX_CMD_DESC_LEN, fname);
        submitReply->pendLimitReason = (char *) my_malloc(MAX_CMD_DESC_LEN, fname);
    }


    subReq->askedHosts = NULL;
    subReq->numAskedHosts = 0;


    subReq->nxf = 0;
    subReq->xf = NULL;


    submitReply->jobId = 0;
    submitReply->queue = "";
    submitReply->subTryInterval = DEF_SUB_TRY_INTERVAL;

    strcpy (submitReply->badJobName, "");
    strcpy (submitReply->pendLimitReason, "");

}

static int
sendBack (int reply, struct submitReq *submitReq,
          struct submitMbdReply *submitReply, int chfd)
{
    static char             fname[] = "sendBack()";
    char                    reply_buf[MSGSIZE / 2];
    XDR                     xdrs2;
    struct LSFHeader        replyHdr;

    if (submitReq->nxf > 0)
        FREEUP(submitReq->xf);


    xdrmem_create(&xdrs2, reply_buf, MSGSIZE / 2, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;
    if (!xdr_encodeMsg(&xdrs2, (char *) submitReply, &replyHdr,
                       xdr_submitMbdReply, 0, NULL)) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_encodeMsg");
        xdr_destroy(&xdrs2);
        return (-1);
    }
    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) != XDR_GETPOS(&xdrs2))
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M, fname, "chanWrite_",
                  XDR_GETPOS(&xdrs2));
    xdr_destroy(&xdrs2);
    return (0);

}


static int
sendBackPack(int overallReply, int successCount, int firstError,
             struct submitMbdReply *replyArray, int jobCount,
             int failCount, int chfd)
{
    static char fname[] = "sendBackPack()";
    char *reply_buf = NULL;
    int reply_buf_size;
    XDR xdrs;
    struct LSFHeader replyHdr;
    struct submitMbdPackReply packReply;
    int i, replyLen;
    int return_code = 0;

    memset(&packReply, 0, sizeof(struct submitMbdPackReply));

    // Calculate required buffer size dynamically based on job count
    // in sendBack() it use (MSGSIZE / 2) for submitMbdReply.
    reply_buf_size = ALIGNWORD_(sizeof(struct submitMbdPackReply)
            + jobCount * (MSGSIZE / 2)
//            + jobCount * (sizeof(struct submitMbdReply))
//            + jobCount * (sizeof(char *) + MAX_CMD_DESC_LEN) // pendLimitReason length
//            + jobCount * (sizeof(char *) + MAX_LSB_NAME_LEN) // queue length
//            + jobCount * (sizeof(char *) + MAX_CMD_DESC_LEN) // badJobName length
            + sizeof(struct LSFHeader)
            + 100) + 4;

    reply_buf = (char *) my_malloc(reply_buf_size, fname);
    if (!reply_buf) {
        ls_syslog(LOG_ERR, "%s: Failed to allocate reply buffer (%d bytes)",
                  fname, reply_buf_size);
        return_code = -1;
        return return_code;
    }

    if (logclass & (LC_TRACE | LC_EXEC))
        ls_syslog(LOG_DEBUG, "%s: Preparing pack reply, jobs=%d, success=%d, buffer=%d bytes",
                  fname, jobCount, successCount, reply_buf_size);

    /* Initialize pack reply */
    memset(&packReply, 0, sizeof(struct submitMbdPackReply));

    packReply.numJobs = jobCount;
    packReply.numSuccess = successCount;
    packReply.numFailed = failCount;

    packReply.submitMbdReps = (struct submitMbdReply *)calloc(jobCount, sizeof(struct submitMbdReply));

    if (!packReply.submitMbdReps) {
        ls_syslog(LOG_ERR, "%s: Failed to allocate submitMbdReps array", fname);
        FREEUP(reply_buf);
        return_code = -1;
        return return_code;
    }

    for (i = 0; i < jobCount; i++) {
        memcpy(&(packReply.submitMbdReps[i]), &(replyArray[i]), sizeof(struct submitMbdReply));
    }

    /* Serialize and send */
    xdrmem_create(&xdrs, reply_buf, reply_buf_size, XDR_ENCODE);

    initLSFHeader_(&replyHdr);
    replyHdr.opCode = overallReply;

    if (!xdr_encodeMsg(&xdrs, (char *)&packReply, &replyHdr,
                       xdr_submitMbdPackReply, 0, NULL)) {
        ls_syslog(LOG_ERR, "%s: xdr_encodeMsg failed for %d jobs (buffer size: %d)",
                  fname, jobCount, reply_buf_size);
        xdr_destroy(&xdrs);
        FREEUP(reply_buf);
        return_code = -1;
        goto cleanup_arrays;
    }

    replyLen = XDR_GETPOS(&xdrs);
    ls_syslog(LOG_INFO, "%s: Encoded %d jobs, actual size=%d, buffer size=%d (%.1f%% used)",
              fname, jobCount, replyLen, reply_buf_size,
              (100.0 * replyLen / reply_buf_size));
    if (chanWrite_(chfd, reply_buf, replyLen) != replyLen) {
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M, fname, "chanWrite_", replyLen);
        xdr_destroy(&xdrs);
        FREEUP(reply_buf);
        return_code = 0;
        goto cleanup_arrays;
    }

    xdr_destroy(&xdrs);
    FREEUP(reply_buf);

    if (logclass & LC_COMM && overallReply == LSBE_NO_ERROR)
        ls_syslog(LOG_DEBUG, "%s: Sent pack reply (%d bytes) with %d jobs",
                  fname, replyLen, jobCount);

cleanup_arrays:
    FREEUP(packReply.submitMbdReps);
    return return_code;
}


void
doNewJobReply(struct sbdNode *sbdPtr, int exception)
{
    static char fname[] = "doNewJobReply";
    struct LSFHeader replyHdr;
    XDR xdrs;
    struct jData *jData = sbdPtr->jData;

    struct jobReply jobReply;
    struct Buffer *buf;
    struct LSFHeader hdr;
    int cc, s, svReason, replayReason;

    if (logclass & LC_COMM)
        ls_syslog(LOG_DEBUG, "%s: Entering ...", fname);


    if (jData->jobPid != 0)
        return;

    if (exception == TRUE || chanRecv_(sbdPtr->chanfd, &buf) < 0) {
        if (exception == TRUE)
            ls_syslog(LOG_ERR, _i18n_msg_get(ls_catd , NL_SETN, 7887,
                                             "%s: Exception bit of <%d> is set for job <%s>"), /* catgets 7887 */
                      fname, sbdPtr->chanfd, lsb_jobid2str(jData->jobId));
        else
            ls_syslog(LOG_ERR, I18N_JOB_FAIL_S,
                      fname,
                      lsb_jobid2str(jData->jobId),
                      "chanRecv_");

        if (IS_START(jData->jStatus)) {
            jData->newReason = PEND_JOB_START_FAIL;
            jStatusChange(jData, JOB_STAT_PEND, LOG_IT, fname);
        }
        return;
    }

    xdrmem_create(&xdrs, buf->data, buf->len, XDR_DECODE);

    if (!xdr_LSFHeader(&xdrs, &replyHdr)) {
        ls_syslog(LOG_ERR, I18N_JOB_FAIL_S,
                  fname,
                  lsb_jobid2str(jData->jobId),
                  "xdr_LSFHeader");

        if (IS_START(jData->jStatus)) {
            jData->newReason = PEND_JOB_START_FAIL;
            jStatusChange(jData, JOB_STAT_PEND, LOG_IT, fname);
        }
        goto Leave;
    }

#ifdef INTER_DAEMON_AUTH
    if (authSbdRequest(sbdPtr, &xdrs, &replyHdr, NULL) != LSBE_NO_ERROR) {
        ls_syslog(LOG_ERR, I18N_JOB_FAIL_S, fname,
                  lsb_jobid2str(jData->jobId), "authSbdRequest");
        if (IS_START(jData->jStatus)) {
            jData->newReason = PEND_JOB_START_FAIL;
            jStatusChange(jData, JOB_STAT_PEND, LOG_IT, fname);
        }
        goto Leave;
    }
#endif

    if (replyHdr.opCode != ERR_NO_ERROR) {
        if (IS_START(jData->jStatus)) {

            replayReason = jobStartError(jData, (sbdReplyType) replyHdr.opCode);
            svReason = jData->newReason;
            jData->newReason = replayReason;
            jStatusChange(jData, JOB_STAT_PEND, LOG_IT, fname);
            jData->newReason = svReason;
        }
        goto Leave;
    }

    if(!xdr_jobReply(&xdrs, &jobReply, &replyHdr)) {
        ls_syslog(LOG_ERR, I18N_JOB_FAIL_S,
                  fname, lsb_jobid2str(jData->jobId), "xdr_jobReply");
        if (IS_START(jData->jStatus)) {
            jData->newReason =  PEND_JOB_START_FAIL;
            jStatusChange(jData, JOB_STAT_PEND, LOG_IT, fname);
        }
        goto Leave;
    }

    if (IS_START(jData->jStatus)) {
        jData->jobPid = jobReply.jobPid;
        jData->jobPGid = jobReply.jobPGid;

        log_startjobaccept(jData);

        if (daemonParams[LSB_MBD_BLOCK_SEND].paramValue == NULL) {
            struct Buffer *replyBuf;

            if (chanAllocBuf_(&replyBuf, sizeof(struct LSFHeader)) < 0) {
                ls_syslog(LOG_ERR, I18N_FUNC_FAIL_M, fname, "chanAllocBuf_");
                goto Leave;
            }

            memcpy((char *) replyBuf->data, (char *) buf->data,
                   LSF_HEADER_LEN);

            replyBuf->len = LSF_HEADER_LEN;

            if (chanEnqueue_(sbdPtr->chanfd, replyBuf) < 0) {
                ls_syslog(LOG_ERR, I18N_FUNC_FAIL_M, fname, "chanEnqueue");
                chanFreeBuf_(replyBuf);
            } else {

                sbdPtr->reqCode = MBD_NEW_JOB_KEEP_CHAN;
                if(chanUpdateListenEvents(sbdPtr->chanfd, EPOLLIN|EPOLLOUT|EPOLLERR) < 0){
                    ls_syslog(LOG_ERR, "%s: chanUpdateListenEvents() failed %m", __func__);
                }
            }
        } else {

            initLSFHeader_(&hdr);
            hdr.opCode = LSBE_NO_ERROR;

            s = chanSock_(sbdPtr->chanfd);
            io_block_(s);

            if ((cc = writeEncodeHdr_(sbdPtr->chanfd, &hdr, chanWrite_)) < 0) {
                ls_syslog(LOG_ERR, I18N_JOB_FAIL_S_MM,
                          fname, lsb_jobid2str(jData->jobId), "writeEncodeHdr");
            }
        }
    }

Leave:

    xdr_destroy(&xdrs);
    chanFreeBuf_(buf);

}


void
doProbeReply(struct sbdNode *sbdPtr, int exception)
{
    struct LSFHeader replyHdr;
    XDR xdrs;
    char *toHost = sbdPtr->hData->host;
    struct Buffer *buf;

    if (logclass & LC_COMM)
        ls_syslog(LOG_DEBUG, "%s: Entering ...", __func__);

    if (exception == TRUE
        || chanRecv_(sbdPtr->chanfd, &buf) < 0) {

        if (exception == TRUE)
            ls_syslog(LOG_ERR, "\
%s: exception bit %d is set for host %s", __func__,
                      sbdPtr->chanfd,
                      toHost);
        else
            ls_syslog(LOG_ERR, "\
%s: chanRecv_() failed calling host %s", __func__, toHost);

        sbdPtr->hData->flags |= HOST_NEEDPOLL;
        return;
    }

    xdrmem_create(&xdrs, buf->data, buf->len, XDR_DECODE);

    if (!xdr_LSFHeader(&xdrs, &replyHdr)) {
        ls_syslog(LOG_ERR, "\
%s: xdr_LSFHeader() failed calling host %s", __func__, toHost);
        sbdPtr->hData->flags |= HOST_NEEDPOLL;
        goto hout;
    }

    if (replyHdr.opCode != ERR_NO_ERROR) {
        ls_syslog(LOG_ERR, "\
%s: sbatchd replied %d from host %s",
                  __func__, replyHdr.opCode, toHost);
        goto hout;
    }

    if (logclass & LC_COMM)
        ls_syslog(LOG_DEBUG, "\
%s: got ok probe reply from host %s", __func__, toHost);

hout:

    xdr_destroy(&xdrs);
    chanFreeBuf_(buf);
}

void
doSwitchJobReply(struct sbdNode *sbdPtr, int exception)
{
    static char fname[] = "doSwitchJobReply";
    struct LSFHeader replyHdr;
    XDR xdrs;
    struct jData *jData = sbdPtr->jData;
    char *toHost = sbdPtr->hData->host;
    struct jobReply jobReply;
    struct Buffer *buf;


    if (logclass & LC_COMM)
        ls_syslog(LOG_DEBUG, "%s: Entering ...", fname);

    if (!IS_START (jData->jStatus))

        return;

    if (exception == TRUE || chanRecv_(sbdPtr->chanfd, &buf) < 0) {
        if (exception == TRUE)
            ls_syslog(LOG_ERR, _i18n_msg_get(ls_catd , NL_SETN, 7898,
                                             "%s: Exception bit of <%d> is set for job <%s>"), /* catgets 7898 */
                      fname,
                      sbdPtr->chanfd,
                      lsb_jobid2str(jData->jobId));
        else
            ls_syslog(LOG_ERR, I18N_JOB_FAIL_S,
                      fname,
                      lsb_jobid2str(jData->jobId),
                      "chanRecv_");
        jData->pendEvent.notSwitched = TRUE;
        eventPending = TRUE;
        return;
    }

    xdrmem_create(&xdrs, buf->data, buf->len, XDR_DECODE);

    if (!xdr_LSFHeader(&xdrs, &replyHdr)) {
        ls_syslog(LOG_ERR, I18N_JOB_FAIL_S,
                  fname,
                  lsb_jobid2str(jData->jobId),
                  "xdr_LSFHeader");
        jData->pendEvent.notSwitched = TRUE;
        eventPending = TRUE;
        goto Leave;
    }

#ifdef INTER_DAEMON_AUTH
    if (authSbdRequest(sbdPtr, &xdrs, &replyHdr, NULL) != LSBE_NO_ERROR) {
        ls_syslog(LOG_ERR, I18N_JOB_FAIL_S, fname,
                  lsb_jobid2str(jData->jobId), "authSbdRequest");
        jData->pendEvent.notSwitched = TRUE;
        eventPending = TRUE;
        goto Leave;
    }
#endif

    switch (replyHdr.opCode) {
        case ERR_NO_ERROR:
            if (!xdr_jobReply (&xdrs, &jobReply, &replyHdr)
                || jData->jobId != jobReply.jobId ) {
                if (jData->jobId != jobReply.jobId )
                    ls_syslog(LOG_ERR, _i18n_msg_get(ls_catd , NL_SETN, 7901,
                                                     "%s: Got bad jobId <%s> for job <%s>"), /* catgets 7901 */
                              fname,
                              lsb_jobid2str(jobReply.jobId),
                              lsb_jobid2str(jData->jobId));
                else
                    ls_syslog(LOG_ERR, I18N_JOB_FAIL_S,
                              fname, lsb_jobid2str(jData->jobId),
                              "xdr_jobReply");
            }
            break;
        case ERR_NO_JOB:
            job_abort(jData, JOB_MISSING);
            ls_syslog(LOG_INFO, (_i18n_msg_get(ls_catd , NL_SETN, 7913, "%s: Job <%s> was missing by sbatchd on host <%s>\n")), fname, lsb_jobid2str(jData->jobId), toHost);
            /* catgets 7913 */
            break;
        case ERR_JOB_FINISH:
            break;
        case ERR_BAD_REQ:
            ls_syslog(LOG_ERR, _i18n_msg_get(ls_catd , NL_SETN, 7903,
                                             "%s: Job <%s>: sbatchd on host <%s> complained of bad request"), fname, lsb_jobid2str(jData->jobId), toHost); /* catgets 7903 */
            break;
        default:
            ls_syslog(LOG_ERR, _i18n_msg_get(ls_catd , NL_SETN, 7904,
                                             "%s: Job <%s>: Illegal reply code <%d> from sbatchd on host <%s>"), fname, lsb_jobid2str(jData->jobId), replyHdr.opCode, toHost); /* catgets 7904 */
    }

Leave:

    xdr_destroy(&xdrs);
    chanFreeBuf_(buf);

}


void
doSignalJobReply(struct sbdNode *sbdPtr, int exception)
{
    static char fname[] = "doSignalJobReply";
    struct LSFHeader replyHdr;
    XDR xdrs;
    struct jData *jData = sbdPtr->jData;

    struct jobReply jobReply;
    struct Buffer *buf;

    if (logclass & LC_COMM)
        ls_syslog(LOG_DEBUG, "%s: Entering ...", fname);

    if (IS_FINISH(jData->jStatus)) {

        return;
    } else if (IS_PEND (jData->jStatus)) {

        if (sbdPtr->sigVal != SIG_CHKPNT && sbdPtr->sigVal != SIG_CHKPNT_COPY) {
            sigPFjob (jData, sbdPtr->sigVal, 0, now);
        }
        return;
    }

    if (exception == TRUE || chanRecv_(sbdPtr->chanfd, &buf) < 0) {
        if (exception == TRUE)
            ls_syslog(LOG_ERR, _i18n_msg_get(ls_catd , NL_SETN, 7905,
                                             "%s: Exception bit of <%d> is set for job <%s>"), /* catgets 7905 */
                      fname, sbdPtr->chanfd, lsb_jobid2str(jData->jobId));
        else
            ls_syslog(LOG_ERR, I18N_JOB_FAIL_S_M,
                      fname,
                      lsb_jobid2str(jData->jobId),
                      "chanRecv_");
        addPendSigEvent(sbdPtr);
        return;
    }


    xdrmem_create(&xdrs, buf->data, buf->len, XDR_DECODE);

    if (!xdr_LSFHeader(&xdrs, &replyHdr)) {
        ls_syslog(LOG_ERR, I18N_JOB_FAIL_S_M,
                  fname,
                  lsb_jobid2str(jData->jobId),
                  "xdr_LSFHeader");
        addPendSigEvent(sbdPtr);
        goto Leave;
    }

#ifdef INTER_DAEMON_AUTH
    if (authSbdRequest(sbdPtr, &xdrs, &replyHdr, NULL) != LSBE_NO_ERROR) {
        ls_syslog(LOG_ERR, I18N_JOB_FAIL_S, fname,
                  lsb_jobid2str(jData->jobId), "authSbdRequest");
        addPendSigEvent(sbdPtr);
        goto Leave;
    }
#endif

    if (logclass & LC_SIGNAL)
        ls_syslog(LOG_DEBUG, "%s: Job <%s> sigVal %d got reply code=%d",
                  fname, lsb_jobid2str(jData->jobId),
                  sbdPtr->sigVal, replyHdr.opCode);

    signalReplyCode(replyHdr.opCode, jData, sbdPtr->sigVal, sbdPtr->sigFlags);

    switch (replyHdr.opCode) {
        case ERR_NO_ERROR:
            if (!xdr_jobReply (&xdrs, &jobReply, &replyHdr)
                || jData->jobId != jobReply.jobId ) {
                if (jData->jobId != jobReply.jobId )
                    ls_syslog(LOG_ERR, _i18n_msg_get(ls_catd , NL_SETN, 7908,
                                                     "%s: Got bad jobId <%s> for job <%s>"),  /* catgets 7908 */
                              fname, lsb_jobid2str(jobReply.jobId), jData->jobId);
                else
                    ls_syslog(LOG_ERR, I18N_JOB_FAIL_S_M,
                              fname, lsb_jobid2str(jData->jobId),
                              "xdr_jobReply");
                addPendSigEvent(sbdPtr);
            } else {
                jobStatusSignal(replyHdr.opCode, jData, sbdPtr->sigVal,
                                sbdPtr->sigFlags, &jobReply);
            }
            break;

        case ERR_NO_JOB:
            if (getJobData (jData->jobId) != NULL)
                addPendSigEvent(sbdPtr);
            break;

        default:
            addPendSigEvent(sbdPtr);
    }

Leave:

    xdr_destroy(&xdrs);
    chanFreeBuf_(buf);

}



static void
addPendSigEvent(struct sbdNode *sbdPtr)
{
    struct jData *jData = sbdPtr->jData;

    if ((sbdPtr->sigVal == SIG_CHKPNT) || (sbdPtr->sigVal == SIG_CHKPNT_COPY)) {

        if (jData->pendEvent.sig1 == SIG_NULL) {
            jData->pendEvent.sig1 = sbdPtr->sigVal;
            jData->pendEvent.sig1Flags = sbdPtr->sigFlags;
        }
    } else {
        if (jData->pendEvent.sig == SIG_NULL)
            jData->pendEvent.sig = sbdPtr->sigVal;
    }

    eventPending = TRUE;

}



int
ctrlMbdDebug(struct debugReq *pdebug,  struct lsfAuth *auth)
{
    static char fname[]="ctrlMbdDebug";
    int opCode, level, newClass, options;
    char logFileName[MAXLSFNAMELEN];
    char lsfLogDir[MAXPATHLEN];
    char *dir=NULL;

    memset(logFileName, 0, sizeof(logFileName));
    memset(lsfLogDir, 0, sizeof(lsfLogDir));

    if (!isAuthManager(auth) && auth->uid != 0 ) {
        ls_syslog(LOG_CRIT,
                  I18N(7916,"ctrlMbdDebug: uid <%d> not allowed to perform control operation"),/*catgets 7916*/
                  auth->uid);
        return (LSBE_PERMISSION);
    }

    opCode = pdebug->opCode;
    level = pdebug->level;
    newClass = pdebug->logClass;
    options  = pdebug->options;

    if (pdebug->logFileName[0] != '\0') {
        if (((dir=strrchr(pdebug->logFileName,'/')) != NULL) ||
            ((dir=strrchr(pdebug->logFileName,'\\')) != NULL)) {
            dir++;
            ls_strcat(logFileName, sizeof(logFileName), dir);
            *(--dir)='\0';
            ls_strcat(lsfLogDir, sizeof(lsfLogDir), pdebug->logFileName);
        }
        else {
            ls_strcat(logFileName, sizeof(logFileName), pdebug->logFileName);
            if (daemonParams[LSF_LOGDIR].paramValue
                && *(daemonParams[LSF_LOGDIR].paramValue)) {
                ls_strcat(lsfLogDir, sizeof(lsfLogDir),
                          daemonParams[LSF_LOGDIR].paramValue);
            }
            else {
                lsfLogDir[0] = '\0';
            }
        }
        ls_strcat(logFileName, sizeof(logFileName), ".mbatchd");
    }
    else {
        ls_strcat(logFileName, sizeof(logFileName), "mbatchd");
        if (daemonParams[LSF_LOGDIR].paramValue
            && *(daemonParams[LSF_LOGDIR].paramValue)) {
            ls_strcat(lsfLogDir, sizeof(lsfLogDir),
                      daemonParams[LSF_LOGDIR].paramValue);
        } else {
            lsfLogDir[0] = '\0';
        }
    }

    if (options==1) {

        struct config_param *plp;

        for (plp = daemonParams; plp->paramName != NULL; plp++) {
            if (plp->paramValue != NULL)
                FREEUP(plp->paramValue);
        }

        if (initenv_(daemonParams, env_dir) < 0) {
            ls_openlog("mbatchd", daemonParams[LSF_LOGDIR].paramValue,
                       (debug > 1 || lsb_CheckMode),
                       daemonParams[LSF_LOG_MASK].paramValue);
            ls_syslog(LOG_ERR, I18N_FUNC_FAIL_MM, fname, "initenv_");

            if (!lsb_CheckMode)
                mbdDie(MASTER_FATAL);
            else
                lsb_CheckError = FATAL_ERR;
            return(lsb_CheckError);
        }

        getLogClass_(daemonParams[LSB_DEBUG_MBD].paramValue,
                     daemonParams[LSB_TIME_MBD].paramValue);

        closelog();

        if (lsb_CheckMode)
            ls_openlog("mbatchd", daemonParams[LSF_LOGDIR].paramValue, TRUE,
                       "LOG_WARN");
        else if (debug > 1)
            ls_openlog("mbatchd", daemonParams[LSF_LOGDIR].paramValue, TRUE,
                       daemonParams[LSF_LOG_MASK].paramValue);
        else
            ls_openlog("mbatchd", daemonParams[LSF_LOGDIR].paramValue,
                       FALSE, daemonParams[LSF_LOG_MASK].paramValue);
        if (logclass & LC_TRACE)
            ls_syslog(LOG_DEBUG, "%s: logclass=%x", fname, logclass);

        return(LSBE_NO_ERROR);
    }

    if (opCode==MBD_DEBUG) {

        if (logclass & LC_TRACE)
            ls_syslog(LOG_DEBUG,
                      "ctrMbdDebug:filename= %s: newclass=%x, level = %d",
                      logFileName, newClass, level);
        putMaskLevel(level,  &(daemonParams[LSF_LOG_MASK].paramValue));

        if (logclass & LC_TRACE)
            ls_syslog(LOG_DEBUG, "%s: LSF_LOG_MASK =%s", fname, daemonParams[LSF_LOG_MASK].paramValue);

        if (newClass >= 0)
            logclass = newClass;

        if ( pdebug->level>=0 ){


            closelog();

            if (debug > 1)
                ls_openlog(logFileName, lsfLogDir,
                           TRUE, daemonParams[LSF_LOG_MASK].paramValue);
            else
                ls_openlog(logFileName, lsfLogDir,
                           FALSE, daemonParams[LSF_LOG_MASK].paramValue);
        }


    }
    else if (opCode == MBD_TIMING) {

        if (level>=0)
            timinglevel = level;
        if (pdebug->logFileName[0] != '\0') {
            closelog();
            if (debug > 1)
                ls_openlog(logFileName, lsfLogDir, TRUE,
                           daemonParams[LSF_LOG_MASK].paramValue);
            else
                ls_openlog(logFileName, lsfLogDir,FALSE,
                           daemonParams[LSF_LOG_MASK].paramValue);
        }
    }
    else {
        ls_perror("No this debug command!\n");
        return (-1);
    }

    return (LSBE_NO_ERROR);

}


int
do_debugReq(XDR * xdrs, int chfd, struct sockaddr_in * from,
            char *hostName, struct LSFHeader * reqHdr, struct lsfAuth * auth)
{
    static char fname[]="do_debugReq";
    struct debugReq   debugReq;
    char                reply_buf[MSGSIZE];
    XDR                 xdrs2;
    int                 reply;
    struct LSFHeader        replyHdr;

    if (!xdr_debugReq(xdrs, &debugReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_debugReq");
    } else {
        if ( debugReq.opCode == 1 || debugReq.opCode == 2)
            reply = ctrlMbdDebug(&debugReq, auth);
        else if ( debugReq.opCode == 3 || debugReq.opCode == 4){

            reply = callSbdDebug(&debugReq);
            if (reply == ERR_NO_ERROR)
                reply = LSBE_NO_ERROR;
            else
                reply = LSBE_SBATCHD;
        }

        else
        {
            ls_syslog(LOG_ERR, _i18n_msg_get(ls_catd , NL_SETN, 7912,
                                             "%s: Bad opCode <%d>"), /* catgets 7912 */
                      fname,
                      debugReq.opCode);
            return -1;
        }
    }

    xdrmem_create(&xdrs2, reply_buf, MSGSIZE, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;

    replyHdr.length = 0;
    if (!xdr_LSFHeader(&xdrs2, &replyHdr)) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_LSFHeader");
        xdr_destroy(&xdrs2);
        return -1;
    }

    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M,
                  fname,
                  "chanWrite_",
                  XDR_GETPOS(&xdrs2));
        xdr_destroy(&xdrs2);
        return -1;
    }
    xdr_destroy(&xdrs2);
    return 0;

}

int
do_resourceInfoReq (XDR *xdrs, int chfd, struct sockaddr_in *from,
                    struct LSFHeader *reqHdr)
{
    static char fname[] = "do_resourceInfoReq";
    XDR                     xdrs2;
    struct resourceInfoReq  resInfoReq;
    struct lsbShareResourceInfoReply   resInfoReply;
    int                     reply;
    char                   *reply_buf;
    int                     len = 0, i, j;
    struct LSFHeader        replyHdr;
    char                   *replyStruct;


    if (logclass & LC_TRACE)
        ls_syslog(LOG_DEBUG1, "%s: Entering this routine...", fname);

    resInfoReply.numResources = 0;
    resInfoReply.resources = NULL;

    if (!xdr_resourceInfoReq (xdrs, &resInfoReq, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_resourceInfoReq");
        len = MSGSIZE;
    } else {
        if (numResources == 0) {
            reply = LSBE_NO_RESOURCE;
            len = MSGSIZE;
        } else {
            reply = checkResources (&resInfoReq, &resInfoReply);

            len = ALIGNWORD_(resInfoReply.numResources
                             * (sizeof(struct lsbSharedResourceInfo) + MAXLSFNAMELEN)) + 100;

            for (i = 0; i < resInfoReply.numResources; i++) {
                for (j = 0; j < resInfoReply.resources[i].nInstances; j++) {
                    len += ALIGNWORD_(sizeof (struct lsbSharedResourceInstance)
                                      + MAXLSFNAMELEN
                                      + (resInfoReply.resources[i].instances[j].nHosts
                                         * MAXHOSTNAMELEN)) + 4;
                }
            }
        }
        len += 4*MSGSIZE;
    }
    reply_buf = (char *) my_malloc(len, fname);
    xdrmem_create(&xdrs2, reply_buf, len, XDR_ENCODE);
    xdr_lsffree(xdr_resourceInfoReq, (char *)&resInfoReq, reqHdr);

    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;
    if (reply == LSBE_NO_ERROR || reply == LSBE_BAD_RESOURCE)
        replyStruct = (char *) &resInfoReply;
    else
        replyStruct = (char *) 0;
    if (!xdr_encodeMsg (&xdrs2, replyStruct, &replyHdr,
                        xdr_lsbShareResourceInfoReply, 0 , NULL))
    {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_encodeMsg");
        xdr_destroy(&xdrs2);
        FREEUP(reply_buf);
        freeShareResourceInfoReply (&resInfoReply);
        return(-1);
    }
    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M,
                  fname,
                  "b_write_fix",
                  XDR_GETPOS(&xdrs2));
        xdr_destroy(&xdrs2);
        FREEUP(reply_buf);
        freeShareResourceInfoReply (&resInfoReply);
        return(-1);
    }
    xdr_destroy(&xdrs2);
    FREEUP(reply_buf);
    freeShareResourceInfoReply (&resInfoReply);
    return(0);

}


/********************************************************************************
 * do_rsrcLimitInfoReq
 * Description:
 *     Handle BATCH_RSRC_LIMIT_INFO requests from clients (blimits command).
 *     Decode the request, build a rsrcLimitInfoReply from generalRLConf and
 *     rlAccountTab via buildRsrcLimitInfoReply(), encode and send back.
 ********************************************************************************/
int
do_rsrcLimitInfoReq(XDR *xdrs, int chfd, struct sockaddr_in *from,
                   struct LSFHeader *reqHdr)
{
    static char fname[] = "do_rsrcLimitInfoReq";
    XDR xdrs2;
    struct rsrcLimitInfoReq req;
    struct rsrcLimitInfoReply reply;
    int replyCode;
    char *reply_buf;
    int len;
    struct LSFHeader replyHdr;
    char *replyStruct;

    if (logclass & LC_TRACE)
        ls_syslog(LOG_DEBUG1, "%s: Entering this routine...", fname);

    memset(&req, 0, sizeof(req));
    memset(&reply, 0, sizeof(reply));

    if (!xdr_rsrcLimitInfoReq(xdrs, &req, reqHdr)) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_rsrcLimitInfoReq");
        replyCode = LSBE_XDR;
        len = MSGSIZE;
    } else {
        replyCode = buildRsrcLimitInfoReply(&req, &reply);
        len = sizeof(struct LSFHeader)
              + xdrsize_RsrcLimitInfoReply(&reply) + 100;
    }

    reply_buf = (char *)my_malloc(len, fname);
    xdrmem_create(&xdrs2, reply_buf, len, XDR_ENCODE);

    xdr_lsffree(xdr_rsrcLimitInfoReq, (char *)&req, reqHdr);

    initLSFHeader_(&replyHdr);
    replyHdr.opCode = replyCode;
    replyStruct = (replyCode == LSBE_NO_ERROR) ? (char *)&reply : NULL;

    if (!xdr_encodeMsg(&xdrs2, replyStruct, &replyHdr,
                       xdr_rsrcLimitInfoReply, 0, NULL)) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_encodeMsg");
        xdr_destroy(&xdrs2);
        FREEUP(reply_buf);
        freeRsrcLimitInfoReply(&reply);
        return -1;
    }

    if (chanWrite_(chfd, reply_buf, XDR_GETPOS(&xdrs2)) <= 0) {
        ls_syslog(LOG_ERR, I18N_FUNC_D_FAIL_M, fname,
                  "chanWrite_", XDR_GETPOS(&xdrs2));
        xdr_destroy(&xdrs2);
        FREEUP(reply_buf);
        freeRsrcLimitInfoReply(&reply);
        return -1;
    }

    xdr_destroy(&xdrs2);
    FREEUP(reply_buf);
    freeRsrcLimitInfoReply(&reply);
    return 0;
} /*do_rsrcLimitInfoReq*/


static void
freeJobHead (struct jobInfoHead *jobInfoHead)
{
    if (jobInfoHead == NULL)
        return;

    FREEUP (jobInfoHead->jobIds);
    FREEUP (jobInfoHead->hostNames);

}

static void
freeJobInfoReply (struct jobInfoReply *job)
{
    int i;

    if (job == NULL)
        return;


    freeSubmitReq (job->jobBill);
    if (job->numToHosts > 0) {
        for (i = 0; i < job->numToHosts; i++)
            FREEUP(job->toHosts[i]);
        FREEUP(job->toHosts);
    }
}

static void
freeShareResourceInfoReply (struct  lsbShareResourceInfoReply *reply)
{
    int i, j, k;

    if (reply == NULL)
        return;

    for (i = 0; i < reply->numResources; i++) {
        for (j = 0; j < reply->resources[i].nInstances; j++) {
            FREEUP (reply->resources[i].instances[j].totalValue);
            FREEUP (reply->resources[i].instances[j].rsvValue);
            for (k = 0; k < reply->resources[i].instances[j].nHosts; k++)
                FREEUP (reply->resources[i].instances[j].hostList[k]);
            FREEUP(reply->resources[i].instances[j].hostList);
        }
        FREEUP(reply->resources[i].instances);
    }
    FREEUP (reply->resources);

}

int
do_runJobReq(XDR*                 xdrs,
             int                  chfd,
             struct sockaddr_in*  from,
             struct lsfAuth *     auth,
             struct LSFHeader*    reqHeader)
{
    static char          fname[] = "do_runJobReq()";
    struct runJobRequest runJobRequest;
    XDR                  replyXdr;
    struct LSFHeader     lsfHeader;
    char                 reply_buf[MSGSIZE/2];
    int                  reply;

    memset((struct runJobRequest *)&runJobRequest, 0,
           sizeof(struct runJobRequest));


    if (!xdr_runJobReq(xdrs, &runJobRequest, reqHeader)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_runJobReq");
        goto Reply;
    }


    reply = runJob(&runJobRequest, auth);

Reply:


    xdr_lsffree(xdr_runJobReq, (char *)&runJobRequest, reqHeader);


    xdrmem_create(&replyXdr,
                  reply_buf,
                  MSGSIZE/2,
                  XDR_ENCODE);

    initLSFHeader_(&lsfHeader);
    lsfHeader.opCode = reply;

    if (!xdr_encodeMsg(&replyXdr,
                       NULL,
                       &lsfHeader,
                       xdr_int,
                       0,
                       NULL)) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_encodeMsg");
        xdr_destroy(&replyXdr);
        return(-1);
    }


    if (chanWrite_(chfd,
                   reply_buf,
                   XDR_GETPOS(&replyXdr)) <= 0) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL_MM, fname, "chanWrite_");
        xdr_destroy(&replyXdr);
        return(-1);
    }

    xdr_destroy(&replyXdr);
    return(0);
}

int
do_setJobAttr(XDR * xdrs, int s, struct sockaddr_in * from, char *hostName,
              struct LSFHeader * reqHdr, struct lsfAuth * auth)
{
    static char          fname[] = "do_setJobAttr()";
    struct jobAttrInfoEnt jobAttr;
    struct jData *job;
    XDR xdrs2;
    char reply_buf[MSGSIZE];
    struct LSFHeader replyHdr;
    int reply;

    if (!xdr_jobAttrReq(xdrs, &jobAttr, reqHdr)) {
        reply = LSBE_XDR;
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_jobAttrReq");
    } else {


        if ((job = getJobData (jobAttr.jobId)) == NULL) {
            reply = LSBE_NO_JOB;
            ls_syslog(LOG_DEBUG, "do_setJobAttr: no such job (%s)",
                      lsb_jobid2str(jobAttr.jobId));
        } else if (IS_FINISH(job->jStatus)) {
            reply = LSBE_JOB_FINISH;
            ls_syslog(LOG_DEBUG, "do_setJobAttr: job (%s) finished already",
                      lsb_jobid2str(jobAttr.jobId));
        } else if (!isJobOwner(auth, job)) {
            reply = LSBE_PERMISSION;
            ls_syslog(LOG_DEBUG, "do_setJobAttr: no permission for job (%s)",
                      lsb_jobid2str(jobAttr.jobId));
        } else if (IS_START(job->jStatus)) {
            reply = LSBE_NO_ERROR;
            job->port = jobAttr.port;
            strcpy(jobAttr.hostname, job->hPtr[0]->host);
            log_jobattrset(&jobAttr, auth->uid);
        } else {
            reply = LSBE_JOB_MODIFY;
            ls_syslog(LOG_DEBUG, "do_setJobAttr: job (%s) is not modified",
                      lsb_jobid2str(jobAttr.jobId));
        }
    }

    xdrmem_create(&xdrs2, reply_buf, MSGSIZE, XDR_ENCODE);
    initLSFHeader_(&replyHdr);
    replyHdr.opCode = reply;
    if (!xdr_encodeMsg(&xdrs2, (char *) &jobAttr, &replyHdr, xdr_jobAttrReq,
                       0, NULL)) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "xdr_encodeMsg");
        xdr_destroy(&xdrs2);
        return (-1);
    }
    if (chanWrite_(s, reply_buf, XDR_GETPOS(&xdrs2)) != XDR_GETPOS(&xdrs2)) {
        ls_syslog(LOG_ERR, I18N_FUNC_FAIL, fname, "chanWrite_");
        xdr_destroy(&xdrs2);
        return (-1);
    }
    xdr_destroy(&xdrs2);
    return (0);
}

/* Object dispatch shares the existing selection and access-control paths. */
int
do_outputReq(XDR *xdrs, int chfd, struct sockaddr_in *from,
              struct LSFHeader *hdr, int schedule)
{
    if (hdr->version < _VOLCLAVA_VERSION2_3_) {
        errorBack(chfd, LSBE_PROTOCOL, from);
        return -1;
    }
    switch (hdr->reserved) {
    case OUTPUT_JOB:
    case OUTPUT_JOB_GROUP:
        return do_jobInfoReq(xdrs, chfd, from, hdr, schedule);
    case OUTPUT_HOST:
        return do_hostInfoReq(xdrs, chfd, from, hdr);
    case OUTPUT_QUEUE:
        return do_queueInfoReq(xdrs, chfd, from, hdr);
    default:
        errorBack(chfd, LSBE_BAD_ARG, from);
        return -1;
    }
}
