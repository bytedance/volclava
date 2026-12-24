/*
 * Copyright (C) 2021-2026 Bytedance Ltd. and/or its affiliates
 *
 * $Id: lsb.xdr.c 397 2007-11-26 19:04:00Z mblack $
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

#include <sys/types.h>
#include <netdb.h>
#include <errno.h>
#include <stdlib.h>

#include "lsb.h"
#include "lib.xdr.h"

static int    allocLoadIdx(float **sched, float **stop, int *outSize, int size);

static bool_t xdr_lsbSharedResourceInfo (XDR *, struct lsbSharedResourceInfo *,
                                         struct LSFHeader *);

static bool_t xdr_lsbShareResourceInstance (XDR *xdrs,
					    struct lsbSharedResourceInstance *,
					    struct LSFHeader *);

static int xdrsize_shareAcctInfoEnt(struct shareAcctInfoEnt *, int *);

static bool_t xdr_shareAcctInfoEnt(struct shareAcctInfoEnt *,
                                   XDR *,
                                   struct LSFHeader *);


int  lsbSharedResConfigured_ = FALSE;

extern bool_t xdr_array_string(XDR *, char **, int, int);
extern int getXdrStrlen(char *);
extern int freeShareAcctInfoEnt(struct shareAcctInfoEnt *);

bool_t
xdr_submitReq (XDR *xdrs, struct submitReq *submitReq, struct LSFHeader *hdr)
{

    int i, nLimits;

    if (xdrs->x_op == XDR_FREE) {
        if (submitReq->numAskedHosts > 0 && submitReq->askedHosts != NULL) {
            for (i = 0; i < submitReq->numAskedHosts; i++) {
                FREEUP(submitReq->askedHosts[i]);
            }
            FREEUP(submitReq->askedHosts);
            submitReq->askedHosts = NULL;
        }
        if(submitReq->nxf > 0){
            FREEUP(submitReq->xf);
        }
        submitReq->nxf = 0;
        submitReq->numAskedHosts = 0;
    }

    if (xdrs->x_op == XDR_DECODE) {
	submitReq->fromHost[0] = '\0';
	submitReq->jobFile[0] = '\0';
	submitReq->inFile[0] = '\0';
	submitReq->outFile[0] = '\0';
	submitReq->errFile[0] = '\0';
	submitReq->inFileSpool[0] = '\0';
	submitReq->commandSpool[0] = '\0';
	submitReq->chkpntDir[0] = '\0';
	submitReq->hostSpec[0] = '\0';
        submitReq->cwd[0] = '\0';
        submitReq->subHomeDir[0] = '\0';
        submitReq->submitCwd[0] = '\0';


	FREEUP (submitReq->queue);
        FREEUP (submitReq->command);
        FREEUP (submitReq->jobName);
        FREEUP (submitReq->preExecCmd);
        FREEUP (submitReq->postExecCmd);
        FREEUP (submitReq->dependCond);
        FREEUP (submitReq->resReq);
        FREEUP (submitReq->mailUser);
	FREEUP (submitReq->projectName);
	FREEUP (submitReq->loginShell);
	FREEUP (submitReq->schedHostType);
	FREEUP (submitReq->jobDesc);

	/* Clean up existing askedHosts array if it exists */
	if (submitReq->numAskedHosts > 0 && submitReq->askedHosts != NULL) {
	    for (i = 0; i < submitReq->numAskedHosts; i++)
		FREEUP (submitReq->askedHosts[i]);
            FREEUP (submitReq->askedHosts);
            submitReq->askedHosts = NULL;
        }
        submitReq->numAskedHosts = 0;
    }


    if (!(xdr_u_int(xdrs, (unsigned int*)&submitReq->options) &&
	  xdr_var_string(xdrs, &submitReq->queue) &&
	  xdr_var_string(xdrs, &submitReq->resReq) &&
	  xdr_int(xdrs, &submitReq->numProcessors))) {
        return (FALSE);
    }

    if (!(xdr_string(xdrs, &submitReq->fromHost, MAXHOSTNAMELEN) &&
         xdr_var_string(xdrs, &submitReq->dependCond) &&
         xdr_var_string(xdrs, &submitReq->jobName) &&
         xdr_var_string(xdrs, &submitReq->command) &&
         xdr_string(xdrs, &submitReq->jobFile, MAXFILENAMELEN) &&
         xdr_string(xdrs, &submitReq->inFile, MAXFILENAMELEN) &&
         xdr_string(xdrs, &submitReq->outFile, MAXFILENAMELEN) &&
         xdr_string(xdrs, &submitReq->errFile, MAXFILENAMELEN) &&
         xdr_var_string(xdrs, &submitReq->preExecCmd) &&
         xdr_var_string(xdrs, &submitReq->postExecCmd) &&
         xdr_string(xdrs, &submitReq->hostSpec, MAXHOSTNAMELEN))) {
        return (FALSE);
    }

    if (!xdr_int(xdrs, &submitReq->numAskedHosts))
        return (FALSE);

    if (xdrs->x_op == XDR_DECODE && submitReq->numAskedHosts > 0) {
	submitReq->askedHosts = (char **)
		calloc(submitReq->numAskedHosts, sizeof (char *));
	if (submitReq->askedHosts == NULL) {
	    submitReq->numAskedHosts = 0;
	    return (FALSE);
	}
    }


    for ( i=0;i<submitReq->numAskedHosts;i++ ) {
        if (!xdr_var_string(xdrs, &submitReq->askedHosts[i])) {
	    submitReq->numAskedHosts = i;
	    goto Error0;
        }
    }

    nLimits = LSF_RLIM_NLIMITS;
    if (!xdr_int(xdrs, &nLimits))
	goto Error0;

    for (i = 0; i < nLimits; i++) {
	if (i < LSF_RLIM_NLIMITS) {
	    if (!xdr_int(xdrs, &submitReq->rLimits[i]))
		goto Error0;
	} else {
	    int j;

	    if (!xdr_int(xdrs, &j))
		goto Error0;
	}
    }

    if (!(xdr_time_t(xdrs, &submitReq->submitTime) &&
         xdr_time_t(xdrs, &submitReq->beginTime) &&
         xdr_time_t(xdrs, &submitReq->termTime) &&
         xdr_int(xdrs,&submitReq->umask) &&
         xdr_int(xdrs,&submitReq->sigValue) &&
	 xdr_int(xdrs,&submitReq->restartPid) &&
	 xdr_time_t(xdrs,&submitReq->chkpntPeriod) &&
         xdr_string(xdrs, &submitReq->chkpntDir, MAXFILENAMELEN) &&
         xdr_string(xdrs, &submitReq->subHomeDir, MAXFILENAMELEN) &&
         xdr_string(xdrs, &submitReq->submitCwd, MAXFILENAMELEN) &&
         xdr_string(xdrs, &submitReq->cwd, MAXFILENAMELEN))) {
	goto Error0;
    }

    if (!xdr_int(xdrs, &submitReq->nxf))
	goto Error0;

    if (xdrs->x_op == XDR_DECODE && submitReq->nxf > 0) {
	if ((submitReq->xf = (struct xFile *)
	     calloc(submitReq->nxf, sizeof(struct xFile))) == NULL)
	    goto Error0;
    }

    for (i = 0; i < submitReq->nxf; i++) {
	if (!xdr_arrayElement(xdrs, (char *) &(submitReq->xf[i]),
			      hdr, xdr_xFile))
	    goto Error1;
    }



    if (!xdr_var_string(xdrs, &submitReq->mailUser))
	goto Error1;

    if (!xdr_var_string(xdrs, &submitReq->projectName))
	goto Error1;



    if (!xdr_int(xdrs, &submitReq->niosPort))
	goto Error1;
    if (!xdr_int(xdrs, &submitReq->maxNumProcessors))
	goto Error1;
    if (!xdr_var_string(xdrs, &submitReq->loginShell))
	goto Error1;
    if (!xdr_var_string(xdrs, &submitReq->schedHostType))
	goto Error1;


    /* No need to track askedHosts with static variables */


    if (!xdr_int(xdrs, &submitReq->options2))
        goto Error1;


    if (!(xdr_string(xdrs, &submitReq->inFileSpool, MAXFILENAMELEN) &&
          xdr_string(xdrs, &submitReq->commandSpool, MAXFILENAMELEN))) {
        return (FALSE);
    }

    if (!xdr_int(xdrs, &submitReq->userPriority))
	goto Error1;

    if (!xdr_var_string(xdrs, &submitReq->jobDesc))
        goto Error1;

    return (TRUE);

  Error1:
    if (xdrs->x_op == XDR_DECODE) {
	FREEUP(submitReq->xf);
	submitReq->xf = NULL;
    }

  Error0:
    if (xdrs->x_op == XDR_DECODE) {
	for (i = 0; i < submitReq->numAskedHosts; i++)
	    FREEUP(submitReq->askedHosts[i]);
	FREEUP(submitReq->askedHosts);
	submitReq->askedHosts = NULL;
	submitReq->numAskedHosts = 0;
    }

    return(FALSE);
}

bool_t
xdr_submitPackReq(XDR *xdrs, struct submitPackReq *packReq, struct LSFHeader *hdr)
{

    int i;
    int allocCount = 0;
    static int numJobs = 0;
    static struct submitReq *jobs = NULL;
    static char *sourceFile = NULL;

    if (xdrs->x_op == XDR_DECODE) {
        if (numJobs > 0 && jobs) {
            for (i = 0; i < numJobs; i++) {
                XDR freeXdr;
                xdrmem_create(&freeXdr, NULL, 0, XDR_FREE);
                xdr_submitReq(&freeXdr, &jobs[i], hdr);
                xdr_destroy(&freeXdr);
            }
            FREEUP(jobs);
        }
        numJobs = 0;
        jobs = NULL;
        FREEUP(sourceFile);
        packReq->sourceFile = NULL;
        packReq->jobs = NULL;
    }

    if (xdrs->x_op == XDR_FREE) {
        if (packReq->jobs && packReq->jobCount > 0) {
            for (i = 0; i < packReq->jobCount; i++) {
                XDR freeXdr;
                xdrmem_create(&freeXdr, NULL, 0, XDR_FREE);
                xdr_submitReq(&freeXdr, &packReq->jobs[i], hdr);
                xdr_destroy(&freeXdr);
            }
        }
        FREEUP(packReq->jobs);
        FREEUP(packReq->sourceFile);
        return TRUE;
    }

    if (!(xdr_int(xdrs, &packReq->jobCount) &&
          xdr_int(xdrs, &packReq->options) &&
          xdr_int(xdrs, &packReq->maxConcurrency) &&
          xdr_time_t(xdrs, &packReq->clientTimestamp)))
        return (FALSE);

    if (xdrs->x_op == XDR_DECODE && packReq->jobCount <= 0) {
            return (FALSE);
    }

    if (!(xdr_var_string(xdrs, &packReq->sourceFile)))
        return (FALSE);

    if (xdrs->x_op == XDR_DECODE && packReq->jobCount > 0) {
        packReq->jobs = (struct submitReq *)
                calloc(packReq->jobCount, sizeof(struct submitReq));
        if (packReq->jobs == NULL)
            return (FALSE);
        for (i = 0; i < packReq->jobCount; i++) {
            memset(&packReq->jobs[i], 0, sizeof(struct submitReq));
            packReq->jobs[i].fromHost = (char *)malloc(MAXHOSTNAMELEN);
            packReq->jobs[i].jobFile = (char *)malloc(MAXFILENAMELEN);
            packReq->jobs[i].inFile = (char *)malloc(MAXFILENAMELEN);
            packReq->jobs[i].outFile = (char *)malloc(MAXFILENAMELEN);
            packReq->jobs[i].errFile = (char *)malloc(MAXFILENAMELEN);
            packReq->jobs[i].inFileSpool = (char *)malloc(MAXFILENAMELEN);
            packReq->jobs[i].commandSpool = (char *)malloc(MAXFILENAMELEN);
            packReq->jobs[i].cwd = (char *)malloc(MAXFILENAMELEN);
            packReq->jobs[i].subHomeDir = (char *)malloc(MAXFILENAMELEN);
            packReq->jobs[i].submitCwd = (char *)malloc(MAXFILENAMELEN);
            packReq->jobs[i].chkpntDir = (char *)malloc(MAXFILENAMELEN);
            packReq->jobs[i].hostSpec = (char *)malloc(MAXHOSTNAMELEN);
            if (!packReq->jobs[i].fromHost || !packReq->jobs[i].jobFile ||
                !packReq->jobs[i].inFile || !packReq->jobs[i].outFile ||
                !packReq->jobs[i].errFile || !packReq->jobs[i].inFileSpool ||
                !packReq->jobs[i].commandSpool || !packReq->jobs[i].cwd ||
                !packReq->jobs[i].subHomeDir || !packReq->jobs[i].submitCwd ||
                !packReq->jobs[i].chkpntDir || !packReq->jobs[i].hostSpec) {
                allocCount = i + 1;
                goto Error0;
            }
        }
    }

    allocCount = packReq->jobCount;

    for (i = 0; i < packReq->jobCount; i++) {
        if (!xdr_arrayElement(xdrs, (char *) &(packReq->jobs[i]), hdr, xdr_submitReq, NULL)) {
            packReq->jobCount = i;
            goto Error0;
        }
    }

    if (xdrs->x_op == XDR_DECODE) {
        numJobs = packReq->jobCount;
        jobs = packReq->jobs;
        sourceFile = packReq->sourceFile;
    }
    return (TRUE);

    Error0:
    if (xdrs->x_op == XDR_DECODE) {
        for (i = 0; i < allocCount; i++) {
            XDR freeXdr;
            xdrmem_create(&freeXdr, NULL, 0, XDR_FREE);
            xdr_submitReq(&freeXdr, &packReq->jobs[i], hdr);
            xdr_destroy(&freeXdr);
        }
        FREEUP(packReq->jobs);
        FREEUP(packReq->sourceFile);
        packReq->jobCount = 0;
    }
    return (FALSE);
}

bool_t
xdr_modifyReq (XDR *xdrs, struct  modifyReq *modifyReq, struct LSFHeader *hdr)
{
    int jobArrId, jobArrElemId;

    if (xdrs->x_op == XDR_DECODE) {

        FREEUP (modifyReq->jobIdStr);
    }
    if (xdrs->x_op == XDR_ENCODE) {
	jobId64To32(modifyReq->jobId, &jobArrId, &jobArrElemId);
    }
    if (!(xdr_int(xdrs, &jobArrId) &&
          xdr_int(xdrs, &(modifyReq->delOptions))))
        return(FALSE);

    if (!xdr_arrayElement(xdrs, (char *) &modifyReq->submitReq,
                                                   hdr, xdr_submitReq))
        return(FALSE);


    if (!xdr_var_string(xdrs, &(modifyReq->jobIdStr)))
        return(FALSE);


    if (!(xdr_int(xdrs, &(modifyReq->delOptions2)))) {
        return(FALSE);
    }
    if (!xdr_int(xdrs, &jobArrElemId)) {
        return (FALSE);
    }
    if (xdrs->x_op == XDR_DECODE) {
	jobId32To64(&modifyReq->jobId,jobArrId,jobArrElemId);
    }

    return (TRUE);

}

bool_t
xdr_jobInfoReq (XDR *xdrs, struct jobInfoReq *jobInfoReq, struct LSFHeader *hdr)
{
    int jobArrId, jobArrElemId;
    int hasOutputFields = hdr && hdr->opCode == BATCH_OUTPUT;

    if (xdrs->x_op == XDR_FREE) {
        xdr_var_string(xdrs, &jobInfoReq->userName);
        xdr_var_string(xdrs, &jobInfoReq->queue);
        xdr_var_string(xdrs, &jobInfoReq->host);
        xdr_var_string(xdrs, &jobInfoReq->jobName);
        return TRUE;
    }

    if (xdrs->x_op == XDR_DECODE) {
        jobInfoReq->userName = NULL;
        jobInfoReq->queue = NULL;
        jobInfoReq->host = NULL;
        jobInfoReq->jobName = NULL;
        jobInfoReq->schema.count = 0;
    }

    if (!xdr_var_string(xdrs, &jobInfoReq->userName))
	return (FALSE);

    if (xdrs->x_op == XDR_ENCODE) {
	jobId64To32(jobInfoReq->jobId, &jobArrId, &jobArrElemId);
    }
    if (!(xdr_int(xdrs, &jobArrId)     &&
	    xdr_int(xdrs, &(jobInfoReq->options)) &&
	    xdr_var_string(xdrs, &jobInfoReq->queue)))
        return (FALSE);

    if (!xdr_var_string(xdrs, &jobInfoReq->host))
        return (FALSE);
    if (!xdr_var_string(xdrs, &jobInfoReq->jobName))
        return (FALSE);
    if (!xdr_int(xdrs, &jobArrElemId)) {
        return (FALSE);
    }
    if (xdrs->x_op == XDR_DECODE) {
	jobId32To64(&jobInfoReq->jobId,jobArrId,jobArrElemId);
    }
    if (hasOutputFields) {
        if (!xdr_o_schema(xdrs, &jobInfoReq->schema, JOB_WIRE_COUNT))
            return (FALSE);
    }

    return(TRUE);
}

bool_t
xdr_signalReq (XDR *xdrs, struct signalReq *signalReq, struct LSFHeader *hdr)
{
    int jobArrId, jobArrElemId;

    if (xdrs->x_op == XDR_ENCODE) {
	jobId64To32(signalReq->jobId, &jobArrId, &jobArrElemId);
    }
    if (!(xdr_int(xdrs, &(signalReq->sigValue)) &&
          xdr_int(xdrs, &jobArrId)))
        return(FALSE);


    if (signalReq->sigValue == SIG_CHKPNT
       || signalReq->sigValue == SIG_DELETE_JOB
       || signalReq->sigValue == SIG_ARRAY_REQUEUE) {
	if (!(xdr_time_t(xdrs, &(signalReq->chkPeriod)) &&
              xdr_int(xdrs, &(signalReq->actFlags)))) {
	    return (FALSE);
       }
    }

    if (!xdr_int(xdrs, &jobArrElemId)) {
        return (FALSE);
    }

    if (xdrs->x_op == XDR_DECODE) {
	jobId32To64(&signalReq->jobId,jobArrId,jobArrElemId);
    }

    return(TRUE);
}


bool_t
xdr_lsbMsg(XDR *xdrs, struct lsbMsg *m, struct LSFHeader *hdr)
{
    int xdrrc;
    int jobArrId, jobArrElemId;

    if (xdrs->x_op == XDR_DECODE) {
	m->header->src[0]= '\0';
	m->header->dest[0] = '\0';
    }

    if (xdrs->x_op == XDR_FREE) {
	FREEUP(m->header->src);
	FREEUP(m->header->dest);
	FREEUP(m->msg);
	return(TRUE);
    }

    xdrrc = xdr_int(xdrs, &m->header->msgId);
    if (! xdrrc) goto Failure;

    xdrrc = xdr_int(xdrs, &m->header->usrId);
    if (! xdrrc) goto Failure;

    if (xdrs->x_op == XDR_ENCODE) {
	jobId64To32(m->header->jobId, &jobArrId, &jobArrElemId);
    }
    xdrrc = xdr_int(xdrs, &jobArrId);
    if (! xdrrc) goto Failure;

    xdrrc = xdr_int(xdrs, &m->header->type);
    if (! xdrrc) goto Failure;

    xdrrc = xdr_string(xdrs, &m->header->src, LSB_MAX_SD_LENGTH);
    if (! xdrrc) goto Failure;

    xdrrc = xdr_string(xdrs, &m->header->dest, LSB_MAX_SD_LENGTH);
    if (! xdrrc) goto Failure;

    xdrrc = xdr_var_string(xdrs, &m->msg);
    if (! xdrrc) goto Failure;

    xdrrc = xdr_int(xdrs, &jobArrElemId);
    if (! xdrrc) goto Failure;

    if (xdrs->x_op == XDR_DECODE) {
	jobId32To64(&m->header->jobId,jobArrId,jobArrElemId);
    }

    return(TRUE);

  Failure:
    return(FALSE);

}

bool_t
xdr_submitMbdReply (XDR *xdrs, struct submitMbdReply *reply, struct LSFHeader *hdr)
{
    static char queueName[MAX_LSB_NAME_LEN];
    static char jobName[MAX_CMD_DESC_LEN];
    static char pendLimitReason[MAX_CMD_DESC_LEN];
    int jobArrId, jobArrElemId;

    if (xdrs->x_op == XDR_DECODE) {
        queueName[0] = '\0';
        jobName[0] = '\0';
        pendLimitReason[0] = '\0';
        reply->queue = queueName;
        reply->badJobName = jobName;
        reply->pendLimitReason = pendLimitReason;
    }

    if (xdrs->x_op == XDR_ENCODE) {
        jobId64To32(reply->jobId, &jobArrId, &jobArrElemId);
    }
    if (!(xdr_int(xdrs,&(jobArrId)) &&
    xdr_int(xdrs,&(reply->badReqIndx)) &&
    xdr_int(xdrs,&(reply->subTryInterval)) &&
    xdr_int(xdrs,&(reply->replyCode)) &&
    xdr_string(xdrs, &reply->queue, MAX_LSB_NAME_LEN) &&
    xdr_string(xdrs, &reply->pendLimitReason, MAX_CMD_DESC_LEN) &&
    xdr_string(xdrs, &reply->badJobName, MAX_CMD_DESC_LEN))){
        return (FALSE);
    }

    if (!xdr_int(xdrs, &jobArrElemId)) {
        return (FALSE);
    }

    if (xdrs->x_op == XDR_DECODE) {
        jobId32To64(&reply->jobId,jobArrId,jobArrElemId);
    }
    return(TRUE);
}

bool_t
xdr_submitMbdEnt (XDR *xdrs, struct submitMbdReply *reply, struct LSFHeader *hdr)
{
    char *queueName;
    char *jobName;
    char *pendLimitReason;
    int jobArrId, jobArrElemId;

    queueName = reply->queue;
    jobName = reply->badJobName;
    pendLimitReason = reply->pendLimitReason;

    if (xdrs->x_op == XDR_DECODE) {
        queueName[0] = '\0';
        jobName[0] = '\0';
        pendLimitReason[0] = '\0';
    }

    if (xdrs->x_op == XDR_ENCODE) {
        jobId64To32(reply->jobId, &jobArrId, &jobArrElemId);
    }
    if (!(xdr_int(xdrs,&(jobArrId)) &&
          xdr_int(xdrs,&(reply->badReqIndx)) &&
          xdr_int(xdrs,&(reply->subTryInterval)) &&
          xdr_int(xdrs,&(reply->replyCode)) &&
          xdr_string(xdrs, &queueName, MAX_LSB_NAME_LEN) &&
          xdr_string(xdrs, &pendLimitReason, MAX_CMD_DESC_LEN) &&
          xdr_string(xdrs, &jobName, MAX_CMD_DESC_LEN))){
        return (FALSE);
    }

    if (!xdr_int(xdrs, &jobArrElemId)) {
        return (FALSE);
    }

    if (xdrs->x_op == XDR_DECODE) {
        jobId32To64(&reply->jobId,jobArrId,jobArrElemId);
    }
    return(TRUE);
}

bool_t
xdr_submitMbdPackReply(XDR *xdrs, struct submitMbdPackReply *submitMbdPackRep,
        struct LSFHeader *hdr)
{
    int i;
    struct submitMbdReply *submitMbdRepTmp;
    char *sp;

    static struct submitMbdReply *submitMbdRep = NULL;
    static int curNumRep = 0;
    static char *mem = NULL;

    if (!xdr_int(xdrs, &submitMbdPackRep->numJobs) ||
        !xdr_int(xdrs, &submitMbdPackRep->numSuccess) ||
        !xdr_int(xdrs, &submitMbdPackRep->numFailed)) {
        return (FALSE);
    }

    if (xdrs->x_op == XDR_DECODE) {
        if (curNumRep < submitMbdPackRep->numJobs) {
            submitMbdRepTmp = (struct submitMbdReply *) calloc(submitMbdPackRep->numJobs,
                    sizeof(struct submitMbdReply));
            if (submitMbdRepTmp == NULL) {
                lsberrno = LSBE_NO_MEM;
                return(FALSE);
            }
            if (!(sp = malloc(submitMbdPackRep->numJobs *
                    (MAX_LSB_NAME_LEN + MAX_CMD_DESC_LEN + MAX_CMD_DESC_LEN)))) {
                FREEUP(submitMbdRepTmp);
                lsberrno = LSBE_NO_MEM;
                return(FALSE);
            }
            if (submitMbdRep != NULL){
                FREEUP(mem);
                FREEUP(submitMbdRep);
            }
            submitMbdRep = submitMbdRepTmp;
            curNumRep = submitMbdPackRep->numJobs;
            mem = sp;
            for ( i = 0; i < submitMbdPackRep->numJobs; i++ ){
                submitMbdRep[i].queue = sp;
                sp += MAX_LSB_NAME_LEN;

                submitMbdRep[i].badJobName = sp;
                sp += MAX_CMD_DESC_LEN;

                submitMbdRep[i].pendLimitReason = sp;
                sp += MAX_CMD_DESC_LEN;
            }
        }
        submitMbdPackRep->submitMbdReps = submitMbdRep;
    }

    for (i = 0; i < submitMbdPackRep->numJobs; i++ ){
        if (!xdr_arrayElement(xdrs, (char *)&(submitMbdPackRep->submitMbdReps[i]), hdr,
                              xdr_submitMbdEnt)) {
            return (FALSE);
        }
    }

    return (TRUE);
}

bool_t
xdr_parameterInfo (XDR *xdrs, struct parameterInfo *paramInfo,
                   struct LSFHeader *hdr)
{

    if (xdrs->x_op == XDR_DECODE) {
        FREEUP (paramInfo->defaultQueues);
        FREEUP (paramInfo->defaultHostSpec);
	FREEUP (paramInfo->defaultProject);
	FREEUP (paramInfo->pjobSpoolDir);
	FREEUP (paramInfo->defaultJobCwd);
    }

    if (!(xdr_var_string(xdrs, &paramInfo->defaultQueues) &&
	  xdr_var_string(xdrs, &paramInfo->defaultHostSpec)))
	return (FALSE);

    if (!(xdr_int(xdrs,&(paramInfo->mbatchdInterval)) &&
	  xdr_int(xdrs,&(paramInfo->sbatchdInterval)) &&
	  xdr_int(xdrs,&(paramInfo->subTryInterval)) &&
	  xdr_int(xdrs,&(paramInfo->jobAcceptInterval)) &&
	  xdr_int(xdrs,&(paramInfo->maxDispRetries)) &&
	  xdr_int(xdrs,&(paramInfo->maxSbdRetries)) &&
	  xdr_int(xdrs,&(paramInfo->cleanPeriod)) &&
	  xdr_int(xdrs,&(paramInfo->maxNumJobs)) &&
	  xdr_int(xdrs,&(paramInfo->maxPendJobs)) &&
	  xdr_int(xdrs,&(paramInfo->maxPendSlots)) &&
	  xdr_int(xdrs,&(paramInfo->defaultLimitIgnoreUserGroup)) &&
	  xdr_int(xdrs,&(paramInfo->pgSuspendIt))))
        return (FALSE);

    if (!(xdr_var_string(xdrs, &paramInfo->defaultProject)))
	return(FALSE);

    if (!(xdr_int(xdrs,&(paramInfo->maxJobArraySize)))) {
        return (FALSE);
    }

    if (!xdr_int(xdrs,&(paramInfo->jobTerminateInterval)))
	return(FALSE);

    if (! xdr_bool(xdrs, &paramInfo->disableUAcctMap))
        return(FALSE);

    if (!(xdr_int(xdrs,&(paramInfo->maxJobArraySize))))
        return(FALSE);

    if (!(xdr_var_string(xdrs, &paramInfo->pjobSpoolDir))) {
	return(FALSE);
    }

    if (!(xdr_int(xdrs, &paramInfo->maxUserPriority) &&
	      xdr_int(xdrs, &paramInfo->jobPriorityValue) &&
	      xdr_int(xdrs, &paramInfo->jobPriorityTime))) {
            return(FALSE);
    }

    if (!xdr_int(xdrs, &(paramInfo->maxJobId)))
    {
        return (FALSE);
    }

    if (!(xdr_int(xdrs,&(paramInfo->maxAcctArchiveNum)) &&
	  xdr_int(xdrs,&(paramInfo->acctArchiveInDays)) &&
	  xdr_int(xdrs,&(paramInfo->acctArchiveInSize)))){
	return (FALSE);
    }

    if (!(xdr_int(xdrs,&(paramInfo->jobDepLastSub)) &&
        xdr_int(xdrs,&(paramInfo->sharedResourceUpdFactor)))) {
           return (FALSE);
    }

    if (!(xdr_int(xdrs, &paramInfo->resourcePerTask))) {
        return (FALSE);
    }

    if (!(xdr_float(xdrs, &paramInfo->runTimeFactor) &&
          xdr_float(xdrs, &paramInfo->cpuTimeFactor) &&
          xdr_float(xdrs, &paramInfo->runJobFactor) &&
          xdr_float(xdrs, &paramInfo->histHours))) {
        return (FALSE);
    }

    if (!xdr_int(xdrs, &paramInfo->jobCwdTtl))
        return (FALSE);

    if (!xdr_var_string(xdrs, &paramInfo->defaultJobCwd))
        return (FALSE);

    /* Trailing field: an older mbatchd ends the reply after
     * defaultJobCwd, so a missing value on decode only means the sender
     * predates the flag -- default it to "not explicitly configured". */
    if (!xdr_int(xdrs, &paramInfo->jobCwdTtlSet)) {
        if (xdrs->x_op == XDR_DECODE) {
            paramInfo->jobCwdTtlSet = FALSE;
            return (TRUE);
        }
        return (FALSE);
    }

    if (!(xdr_int(xdrs, &paramInfo->detectIdleJobAfter) &&
          xdr_int(xdrs, &paramInfo->eadminTriggerDuration) &&
          xdr_int(xdrs, &paramInfo->eadminTriggerInterval))) {
        return (FALSE);
    }

    /* Trailing field: an older mbatchd ends the reply here, so a missing
     * value on decode only means the sender does not have it. */
    if (!xdr_int(xdrs, &paramInfo->minSwitchPeriod)) {
        if (xdrs->x_op == XDR_DECODE) {
            paramInfo->minSwitchPeriod = INFINIT_INT;
            return (TRUE);
        }
        return (FALSE);
    }

    return(TRUE);
}

bool_t
xdr_jobInfoHead (XDR *xdrs, struct jobInfoHead *jobInfoHead,
                 struct LSFHeader *hdr)
{
    static __thread char **hostNames;
    static __thread int numJobs, numHosts;
    static __thread LS_LONG_INT *jobIds;
    size_t budget = XDR_QUERY_MEMORY_LIMIT;
    int i, id, element;

    if (!xdr_int(xdrs, &jobInfoHead->numJobs) ||
        !xdr_int(xdrs, &jobInfoHead->numHosts) ||
        jobInfoHead->numJobs < 0 || jobInfoHead->numHosts < 0 ||
        !xdr_has_elements(xdrs, 2 * (size_t)jobInfoHead->numJobs +
                          jobInfoHead->numHosts, 4) ||
        !xdr_budget_take(&budget, jobInfoHead->numJobs, sizeof(*jobIds)) ||
        !xdr_budget_take(&budget, jobInfoHead->numHosts, MAXHOSTNAMELEN + 1 + sizeof(char *)))
        return FALSE;

    if (xdrs->x_op == XDR_DECODE) {
        if (jobInfoHead->numJobs > numJobs) {
            LS_LONG_INT *next = realloc(jobIds, (size_t)jobInfoHead->numJobs * sizeof(*jobIds));
            if (!next)
                goto noMemory;
            jobIds = next;
            numJobs = jobInfoHead->numJobs;
        }
        if (jobInfoHead->numHosts > numHosts) {
            char **next = realloc(hostNames, (size_t)jobInfoHead->numHosts * sizeof(*hostNames));
            if (!next)
                goto noMemory;
            hostNames = next;
            while (numHosts < jobInfoHead->numHosts) {
                hostNames[numHosts] = malloc(MAXHOSTNAMELEN + 1);
                if (!hostNames[numHosts])
                    goto noMemory;
                numHosts++;
            }
        }
        jobInfoHead->jobIds = jobIds;
        jobInfoHead->hostNames = hostNames;
    }

    for (i = 0; i < jobInfoHead->numJobs; i++) {
        if (xdrs->x_op == XDR_ENCODE)
            jobId64To32(jobInfoHead->jobIds[i], &id, &element);
        if (!xdr_int(xdrs, &id))
            return FALSE;
        if (xdrs->x_op == XDR_DECODE)
            jobInfoHead->jobIds[i] = id;
    }

    for (i = 0; i < jobInfoHead->numHosts; i++)
        if (!xdr_string(xdrs, &jobInfoHead->hostNames[i], MAXHOSTNAMELEN))
            return FALSE;

    for (i = 0; i < jobInfoHead->numJobs; i++) {
        if (xdrs->x_op == XDR_ENCODE)
            jobId64To32(jobInfoHead->jobIds[i], &id, &element);
        if (!xdr_int(xdrs, &element))
            return FALSE;
        if (xdrs->x_op == XDR_DECODE)
            jobId32To64(&jobInfoHead->jobIds[i], (int)jobInfoHead->jobIds[i], element);
    }
    return TRUE;

noMemory:
    lsberrno = LSBE_NO_MEM;
    return FALSE;

}

bool_t
xdr_jgrpInfoReply (XDR *xdrs, struct jobInfoReply *jobInfoReply,
		  struct LSFHeader *hdr)
{
    char *sp;
    int jobArrId, jobArrElemId;

    sp = jobInfoReply->userName;
    if (xdrs->x_op == XDR_DECODE) {
	sp[0] = '\0';

        FREEUP( jobInfoReply->jobBill->dependCond );
        FREEUP( jobInfoReply->jobBill->jobName );
    }

    if (xdrs->x_op == XDR_ENCODE) {
	jobId64To32(jobInfoReply->jobId, &jobArrId, &jobArrElemId);
    }
    if (!(xdr_int(xdrs, &jobArrId) &&
	  xdr_int(xdrs, (int *)&(jobInfoReply->status)) &&
	  xdr_int(xdrs, &(jobInfoReply->reasons)) &&
	  xdr_int(xdrs, &(jobInfoReply->subreasons)) &&
	  xdr_time_t(xdrs, &(jobInfoReply->startTime)) &&
	  xdr_time_t(xdrs, &(jobInfoReply->predictedStartTime)) &&
	  xdr_time_t(xdrs, &(jobInfoReply->endTime)) &&
	  xdr_float(xdrs, &(jobInfoReply->cpuTime)) &&
	  xdr_int(xdrs, &(jobInfoReply->numToHosts)) &&
	  xdr_int(xdrs, &jobInfoReply->userId) &&
	  xdr_string(xdrs, &sp, MAXLSFNAMELEN))) {
        return (FALSE);
    }


    if (!(xdr_var_string(xdrs, &jobInfoReply->jobBill->dependCond) &&
	  xdr_time_t(xdrs, &jobInfoReply->jobBill->submitTime) &&
	  xdr_var_string(xdrs, &jobInfoReply->jobBill->jobName))) {
	FREEUP( jobInfoReply->jobBill->dependCond );
	FREEUP( jobInfoReply->jobBill->jobName );
	return(FALSE);
    }

    if (!xdr_int(xdrs, &jobArrElemId)) {
        return (FALSE);
    }

    if (xdrs->x_op == XDR_DECODE) {
	jobId32To64(&jobInfoReply->jobId,jobArrId,jobArrElemId);
    }
    return(TRUE);

}
bool_t
xdr_jobInfoReply (XDR *xdrs, struct jobInfoReply *jobInfoReply,
		  struct LSFHeader *hdr)
{
    char *sp;
    int i, j;
    static __thread float *loadSched = NULL, *loadStop = NULL;
    static __thread int nIdx = 0;
    static __thread int *reasonTb = NULL;
    static __thread int nReasons = 0;
    static __thread struct limitDetailEnt *limitDetailTb = NULL;
    static __thread int nLimitDetail = 0;
    int jobArrId, jobArrElemId;
    int tmpTermCode;
    u_int payloadStart = xdrs->x_op == XDR_DECODE ? XDR_GETPOS(xdrs) : 0;


    if (!(xdr_int(xdrs, (int *) &jobInfoReply->jType) &&
	  xdr_var_string(xdrs, &jobInfoReply->parentGroup) &&
	  xdr_var_string(xdrs, &jobInfoReply->jName))) {
	FREEUP( jobInfoReply->parentGroup );
	FREEUP( jobInfoReply->jName );
	return(FALSE);
    }
    for ( i=0; i<NUM_JGRP_COUNTERS; i++ ) {
	if (!xdr_int(xdrs, (int *) &jobInfoReply->counter[i])) {
	    FREEUP( jobInfoReply->parentGroup );
	    FREEUP( jobInfoReply->jName );
	    return(FALSE);
        }
    }
    if (jobInfoReply->jType == JGRP_NODE_GROUP) {
        return(xdr_jgrpInfoReply(xdrs, jobInfoReply,hdr));
    }


    sp = jobInfoReply->userName;
    if (xdrs->x_op == XDR_DECODE)
	sp[0] = '\0';

    if (xdrs->x_op == XDR_ENCODE) {
	jobId64To32(jobInfoReply->jobId, &jobArrId, &jobArrElemId);
    }
    if (!(xdr_int(xdrs, &jobArrId) &&
	  xdr_int(xdrs, (int *)&(jobInfoReply->status)) &&
	  xdr_int(xdrs, &(jobInfoReply->reasons)) &&
	  xdr_int(xdrs, &(jobInfoReply->subreasons)) &&
	  xdr_time_t(xdrs, &(jobInfoReply->startTime)) &&
	  xdr_time_t(xdrs, &(jobInfoReply->endTime)) &&
	  xdr_float(xdrs, &(jobInfoReply->cpuTime)) &&
	  xdr_int(xdrs, &(jobInfoReply->numToHosts)) &&
	  xdr_int(xdrs, &jobInfoReply->nIdx) &&
	  xdr_int(xdrs, &jobInfoReply->numReasons) &&
	  xdr_int(xdrs, &jobInfoReply->userId) &&
	  xdr_string(xdrs, &sp, MAXLSFNAMELEN))) {
        return (FALSE);
    }

    if (xdrs->x_op == XDR_DECODE) {
	if (jobInfoReply->nIdx > nIdx) {
	    if (allocLoadIdx(&loadSched, &loadStop, &nIdx,
			     jobInfoReply->nIdx) == -1)
		return (FALSE);
	}
	jobInfoReply->loadSched = loadSched;
	jobInfoReply->loadStop = loadStop;

        if (jobInfoReply->numReasons > nReasons) {
            FREEUP (reasonTb);
            nReasons = 0;
            reasonTb = calloc (jobInfoReply->numReasons, sizeof(int));
            if (!reasonTb)
                return (FALSE);
            nReasons = jobInfoReply->numReasons;
        }
        jobInfoReply->reasonTb = reasonTb;
    }

    for (i = 0; i < jobInfoReply->nIdx; i++) {
        if (!xdr_float(xdrs, &jobInfoReply->loadSched[i]) ||
	    !xdr_float(xdrs, &jobInfoReply->loadStop[i]))
            return (FALSE);
    }

    for (i = 0; i < jobInfoReply->numReasons; i++)
        if (!xdr_int(xdrs, &jobInfoReply->reasonTb[i]))
            return (FALSE);

    if (xdrs->x_op == XDR_DECODE && jobInfoReply->numToHosts > 0 ) {
        if ((jobInfoReply->toHosts = (char **)
	         calloc(jobInfoReply->numToHosts, sizeof (char *))) == NULL) {
            jobInfoReply->numToHosts = 0;
	    return (FALSE);
        }
    }
    for ( i=0; i<jobInfoReply->numToHosts; i++ ) {
        if (xdrs->x_op == XDR_DECODE) {
	    jobInfoReply->toHosts[i] = calloc(1, MAXHOSTNAMELEN);
	    if (jobInfoReply->toHosts[i] == NULL) {
		for (j=0; j<i; j++)
		    free(jobInfoReply->toHosts[j]);
		free(jobInfoReply->toHosts);
                jobInfoReply->numToHosts = 0;
                jobInfoReply->toHosts = NULL;
		return (FALSE);
	    }
	}
	sp = jobInfoReply->toHosts[i];
        if (!xdr_string(xdrs, &sp, MAXHOSTNAMELEN)) {
	    if (xdrs->x_op == XDR_DECODE) {
		for (j=0; j<=i; j++)
		    free(jobInfoReply->toHosts[j]);
		free(jobInfoReply->toHosts);
                jobInfoReply->numToHosts = 0;
                jobInfoReply->toHosts = NULL;
	    }
            return (FALSE);
	}
    }

    if (!xdr_arrayElement(xdrs, (char *) (jobInfoReply->jobBill), hdr,
			  xdr_submitReq)) {
	if (xdrs->x_op == XDR_DECODE) {
	    for (j=0; j<jobInfoReply->numToHosts; j++)
		free(jobInfoReply->toHosts[j]);
	    free(jobInfoReply->toHosts);
            jobInfoReply->numToHosts = 0;
            jobInfoReply->toHosts = NULL;
	}
        return(FALSE);
    }

    if (!(xdr_int(xdrs, (int *) &jobInfoReply->exitStatus) &&
	  xdr_int(xdrs, (int *) &jobInfoReply->execUid) &&
	  xdr_var_string(xdrs, &jobInfoReply->execHome) &&
	  xdr_var_string(xdrs, &jobInfoReply->execCwd) &&
	  xdr_var_string(xdrs, &jobInfoReply->execUsername))) {
	FREEUP( jobInfoReply->execHome );
	FREEUP( jobInfoReply->execCwd );
	FREEUP( jobInfoReply->execUsername );
	return(FALSE);
    }

    if (!xdr_time_t(xdrs, &jobInfoReply->reserveTime)
        || !xdr_int(xdrs, &jobInfoReply->jobPid))
	return(FALSE);


    if (!(xdr_time_t(xdrs, &(jobInfoReply->jRusageUpdateTime))))
        return(FALSE);
    if (!(xdr_jRusage(xdrs, &(jobInfoReply->runRusage), hdr)))
        return (FALSE);


    if (!xdr_time_t(xdrs, &(jobInfoReply->predictedStartTime))) {
        return FALSE;
    }


    if (!xdr_u_short(xdrs, &jobInfoReply->port)) {
	return FALSE;
    }

    if (!xdr_int(xdrs, &jobInfoReply->jobPriority)) {
        return FALSE;
    }

    if (!xdr_int(xdrs, &jobArrElemId)) {
        return (FALSE);
    }

    if (xdrs->x_op == XDR_DECODE) {
	jobId32To64(&jobInfoReply->jobId,jobArrId,jobArrElemId);
    }

    if (!xdr_var_string(xdrs, &jobInfoReply->chargedSAAP)) {
        return (FALSE);
    }

    if (!xdr_var_string(xdrs, &jobInfoReply->mergedResReq)) {
        return (FALSE);
    }

    if (!xdr_var_string(xdrs, &jobInfoReply->effeResReq)) {
        return (FALSE);
    }

    if (!xdr_int(xdrs, &jobInfoReply->maxMem)) {
        return FALSE;
    }

    if (!xdr_int(xdrs, &jobInfoReply->avgMem)) {
        return FALSE;
    }

    /* Older v22 peers end the ordinary reply before resource-limit details.
     * Compare with the declared payload length so a truncated new reply still
     * fails instead of being accepted as an old reply. */
    if (xdrs->x_op == XDR_DECODE && hdr &&
        hdr->length == XDR_GETPOS(xdrs) - payloadStart) {
        jobInfoReply->numLimitDetail = 0;
        jobInfoReply->limitDetailTb = NULL;
        return TRUE;
    }

    if (!xdr_int(xdrs, &jobInfoReply->numLimitDetail)) {
        return FALSE;
    }

    if (xdrs->x_op == XDR_DECODE) {
        if (jobInfoReply->numLimitDetail > nLimitDetail) {
            for (i = 0; i < nLimitDetail; i++) {
                FREEUP(limitDetailTb[i].limitName);
                FREEUP(limitDetailTb[i].resName);
            }
            FREEUP(limitDetailTb);
            nLimitDetail = 0;
            limitDetailTb = calloc(jobInfoReply->numLimitDetail,
                                   sizeof(struct limitDetailEnt));
            if (!limitDetailTb)
                return (FALSE);
            nLimitDetail = jobInfoReply->numLimitDetail;
        }
        jobInfoReply->limitDetailTb = limitDetailTb;
        /* Clear any stale string pointers from a previous decode so the
         * xdr_var_string calls below allocate fresh strings. */
        for (i = 0; i < jobInfoReply->numLimitDetail; i++) {
            FREEUP(limitDetailTb[i].limitName);
            FREEUP(limitDetailTb[i].resName);
            limitDetailTb[i].limitName = NULL;
            limitDetailTb[i].resName = NULL;
        }
    }

    for (i = 0; i < jobInfoReply->numLimitDetail; i++) {
        if (!xdr_var_string(xdrs, &jobInfoReply->limitDetailTb[i].limitName) ||
            !xdr_var_string(xdrs, &jobInfoReply->limitDetailTb[i].resName) ||
            !xdr_float(xdrs, &jobInfoReply->limitDetailTb[i].value) ||
            !xdr_int(xdrs, &jobInfoReply->limitDetailTb[i].isPercent) ||
            !xdr_int(xdrs, &jobInfoReply->limitDetailTb[i].hostId)) {
            return (FALSE);
        }
    }

    if (!xdr_float(xdrs, &jobInfoReply->idleFactor)) {
        return (FALSE);
    }

    if (xdrs->x_op == XDR_ENCODE)
        tmpTermCode = jobInfoReply->termCode;
    if (!xdr_int(xdrs, &tmpTermCode)) {
        return FALSE;
    }
    if (xdrs->x_op == XDR_DECODE)
        jobInfoReply->termCode = (termcode_t)tmpTermCode;

    return(TRUE);

}


static bool_t
xdr_o_members(XDR *xdrs, void *row, const struct output_schema *schema,
              const struct xdr_o_field *members)
{
    int i;

    for (i = 0; i < schema->count; i++)
        if (!xdr_o_field(xdrs, row, &members[schema->index[i]]))
            return FALSE;
    return TRUE;
}

static bool_t
xdr_o_exhosts(XDR *xdrs, void *value)
{
    struct jobInfoEnt *job = value;
    int i;
    size_t budget = XDR_QUERY_MEMORY_LIMIT;
    if (xdrs->x_op == XDR_FREE) {
        if (job->exHosts)
            for (i = 0; i < job->numExHosts; i++)
                FREEUP(job->exHosts[i]);
        FREEUP(job->exHosts);
        job->numExHosts = 0;
        return TRUE;
    }
    if (!xdr_int(xdrs, &job->numExHosts) ||
        job->numExHosts < 0 ||
        !xdr_has_elements(xdrs, job->numExHosts, 4) ||
        !xdr_budget_take(&budget, job->numExHosts, sizeof(*job->exHosts)))
        return FALSE;
    if (xdrs->x_op == XDR_DECODE && job->numExHosts) {
        job->exHosts = calloc(job->numExHosts, sizeof(*job->exHosts));
        if (!job->exHosts)
            return FALSE;
    }
    for (i = 0; i < job->numExHosts; i++)
        if (!xdr_var_string(xdrs, &job->exHosts[i]))
            return FALSE;
    return TRUE;
}

bool_t
xdr_o_pids(XDR *xdrs, void *value)
{
    struct jRusage *usage = value;
    int i;
    size_t budget = XDR_QUERY_MEMORY_LIMIT;
    if (xdrs->x_op == XDR_FREE) {
        FREEUP(usage->pidInfo);
        usage->npids = 0;
        return TRUE;
    }
    if (!xdr_int(xdrs, &usage->npids) ||
        usage->npids < 0 ||
        !xdr_has_elements(xdrs, usage->npids, 4) ||
        !xdr_budget_take(&budget, usage->npids, sizeof(*usage->pidInfo)))
        return FALSE;
    if (xdrs->x_op == XDR_DECODE && usage->npids)
        usage->pidInfo = calloc(usage->npids, sizeof(*usage->pidInfo));
    if (usage->npids && !usage->pidInfo)
        return FALSE;
    for (i = 0; i < usage->npids; i++)
        if (!xdr_int(xdrs, &usage->pidInfo[i].pid))
            return FALSE;
    return TRUE;
}

static bool_t
xdr_o_hostSpec(XDR *xdrs, void *value)
{
    return xdr_string(xdrs, value, MAXHOSTNAMELEN);
}

static const struct xdr_o_field xdr_o_jobFields[JOB_WIRE_COUNT] = {
    [JOB_OUTPUT_USER] = {offsetof(struct jobInfoEnt, user), XDR_O_STRING},
    [JOB_OUTPUT_STAT] = {offsetof(struct jobInfoEnt, status), XDR_O_INT},
    [JOB_OUTPUT_QUEUE] = {offsetof(struct jobInfoEnt, submit.queue), XDR_O_STRING},
    [JOB_OUTPUT_FROM_HOST] = {offsetof(struct jobInfoEnt, fromHost), XDR_O_STRING},
    [JOB_OUTPUT_EXEC_HOST] = {0, XDR_O_CUSTOM, xdr_o_exhosts},
    [JOB_OUTPUT_JOB_NAME] = {offsetof(struct jobInfoEnt, submit.jobName), XDR_O_STRING},
    [JOB_OUTPUT_SUBMIT_TIME] = {offsetof(struct jobInfoEnt, submitTime), XDR_O_TIME},
    [JOB_OUTPUT_PROJ_NAME] = {offsetof(struct jobInfoEnt, submit.projectName), XDR_O_STRING},
    [JOB_OUTPUT_CPU_USED] = {offsetof(struct jobInfoEnt, cpuTime), XDR_O_FLOAT},
    [JOB_OUTPUT_MEM] = {offsetof(struct jobInfoEnt, runRusage.mem), XDR_O_INT},
    [JOB_OUTPUT_SWAP] = {offsetof(struct jobInfoEnt, runRusage.swap), XDR_O_INT},
    [JOB_OUTPUT_PIDS] = {offsetof(struct jobInfoEnt, runRusage), XDR_O_CUSTOM, xdr_o_pids},
    [JOB_OUTPUT_START_TIME] = {offsetof(struct jobInfoEnt, startTime), XDR_O_TIME},
    [JOB_OUTPUT_FINISH_TIME] = {offsetof(struct jobInfoEnt, endTime), XDR_O_TIME},
    [JOB_OUTPUT_EXIT_CODE] = {offsetof(struct jobInfoEnt, exitStatus), XDR_O_INT},
    [JOB_OUTPUT_REASONS] = {offsetof(struct jobInfoEnt, reasons), XDR_O_INT},
    [JOB_OUTPUT_MAX_MEM] = {offsetof(struct jobInfoEnt, maxMem), XDR_O_INT},
    [JOB_OUTPUT_AVG_MEM] = {offsetof(struct jobInfoEnt, avgMem), XDR_O_INT},
    [JOB_OUTPUT_HOST_SPEC] = {offsetof(struct jobInfoEnt, submit.hostSpec), XDR_O_CUSTOM, xdr_o_hostSpec},
};

bool_t
xdr_o_jobId(XDR *xdrs, LS_LONG_INT *id)
{
    int jobId, arrayIndex;
    if (xdrs->x_op == XDR_ENCODE)
        jobId64To32(*id, &jobId, &arrayIndex);
    if (!xdr_int(xdrs, &jobId) || !xdr_int(xdrs, &arrayIndex))
        return FALSE;
    if (xdrs->x_op == XDR_DECODE)
        jobId32To64(id, jobId, arrayIndex);
    return TRUE;
}

bool_t
xdr_o_jobOutputRow(XDR *xdrs, struct jobInfoEnt *job, const struct output_schema *schema)
{
    if (xdrs->x_op != XDR_FREE && !xdr_o_jobId(xdrs, &job->jobId))
        return FALSE;
    return xdr_o_members(xdrs, job, schema, xdr_o_jobFields);
}

bool_t
xdr_o_jobOutputHead(XDR *xdrs, struct jobOutputHead *head, struct LSFHeader *hdr)
{
    return xdr_jobInfoHead(xdrs, head->info, hdr) &&
           xdr_o_schema(xdrs, &head->schema, JOB_WIRE_COUNT);
}

bool_t
xdr_queueInfoReply (XDR *xdrs, struct queueInfoReply *qInfoReply,
		    struct LSFHeader *hdr)
{
    int i;
    static __thread int memSize = 0;
    static __thread struct queueInfoEnt *qInfo = NULL;
    static __thread int nIdx = 0;
    static __thread float *loadStop = NULL, *loadSched = NULL;

    if (!(xdr_int(xdrs, &(qInfoReply->numQueues))
	  && xdr_int(xdrs, &(qInfoReply->badQueue))
	  && xdr_int(xdrs, &qInfoReply->nIdx)))
        return (FALSE);

    {
        size_t rowsBudget = XDR_QUERY_MEMORY_LIMIT;
        size_t rowBudget = XDR_QUERY_MEMORY_LIMIT;

        if (qInfoReply->numQueues < 0 || qInfoReply->nIdx < 0 ||
            !xdr_budget_take(&rowBudget, qInfoReply->nIdx, 2 * sizeof(float)) ||
            !xdr_has_elements(xdrs, qInfoReply->numQueues, 4 + 8 * (size_t)qInfoReply->nIdx) ||
            !xdr_budget_take(&rowsBudget, qInfoReply->numQueues,
                             sizeof(struct queueInfoEnt) + 2 * (MAX_LSB_NAME_LEN + 1) +
                             (XDR_QUERY_MEMORY_LIMIT - rowBudget)))
            return FALSE;
    }

    if (xdrs->x_op == XDR_DECODE) {

	if (qInfoReply->numQueues > memSize) {
	    for (i = 0; i < memSize; i++) {
		FREEUP (qInfo[i].queue);
		FREEUP (qInfo[i].hostSpec);
	    }
	    FREEUP (qInfo);


	    memSize = 0;
	    if (!(qInfo = (struct queueInfoEnt *)
		  calloc(qInfoReply->numQueues, sizeof (struct queueInfoEnt))))
		return (FALSE);

	    for (i = 0; i < qInfoReply->numQueues; i++) {
		qInfo[i].queue = NULL;
		qInfo[i].hostSpec = NULL;
		memSize = i + 1;
		if (!(qInfo[i].queue = malloc (MAX_LSB_NAME_LEN + 1))
		    || !(qInfo[i].hostSpec = malloc (MAX_LSB_NAME_LEN + 1)))
		    return (FALSE);
	    }
	}


	for (i = 0; i < qInfoReply->numQueues; i++) {
	    FREEUP (qInfo[i].description);
	    FREEUP (qInfo[i].userList);
	    FREEUP (qInfo[i].hostList);
	    FREEUP (qInfo[i].windows);
            FREEUP (qInfo[i].windowsD);
            FREEUP (qInfo[i].defaultHostSpec);
            FREEUP (qInfo[i].admins);
            FREEUP (qInfo[i].preCmd);
	    FREEUP (qInfo[i].postCmd);
	    FREEUP (qInfo[i].prepostUsername);
	    FREEUP (qInfo[i].requeueEValues);
	    FREEUP (qInfo[i].resReq);
	    FREEUP (qInfo[i].resumeCond);
	    FREEUP (qInfo[i].stopCond);
	    FREEUP (qInfo[i].jobStarter);
	    FREEUP (qInfo[i].chkpntDir);

;
            FREEUP (qInfo[i].suspendActCmd);
            FREEUP (qInfo[i].resumeActCmd);
            FREEUP (qInfo[i].terminateActCmd);
            FREEUP (qInfo[i].userShares);
            if (qInfo[i].shareAcctTree) {
                freeShareAcctInfoEnt(qInfo[i].shareAcctTree);
                FREEUP(qInfo[i].shareAcctTree);
            }
            FREEUP (qInfo[i].actionComment);
        }

	qInfoReply->queues = qInfo;


	if (qInfoReply->numQueues * qInfoReply->nIdx > nIdx
	    && qInfoReply->numQueues > 0) {
	    if (allocLoadIdx(&loadSched, &loadStop, &nIdx,
			     qInfoReply->numQueues * qInfoReply->nIdx) == -1)
		return (FALSE);
	}
    }

    for (i = 0; i < qInfoReply->numQueues; i++) {
	if (xdrs->x_op == XDR_DECODE) {
	    qInfoReply->queues[i].loadSched = loadSched +
		(i * qInfoReply->nIdx);
	    qInfoReply->queues[i].loadStop = loadStop + (i * qInfoReply->nIdx);
	}

        if (!xdr_arrayElement(xdrs, (char *) &(qInfoReply->queues[i]),
                              hdr, xdr_queueInfoEnt, &qInfoReply->nIdx))
            return(FALSE);
    }

    return (TRUE);

}

bool_t
xdr_queueInfoEnt (XDR *xdrs, struct queueInfoEnt *qInfo,
                  struct LSFHeader *hdr, int *nIdx)
{
    char* sp;
    int   i;
    int   j;

    if (xdrs->x_op == XDR_FREE) {
	if (qInfo->chkpntDir != 0) {
	    FREEUP(qInfo->chkpntDir);
	}
	return(TRUE);
    }

    sp = qInfo->queue;
    if (xdrs->x_op == XDR_DECODE) {
	sp[0] = '\0';
        qInfo->suspendActCmd = NULL;
        qInfo->resumeActCmd = NULL;
        qInfo->terminateActCmd = NULL;
    }
    if (!(xdr_string(xdrs, &sp, MAX_LSB_NAME_LEN) &&
          xdr_var_string(xdrs, &qInfo->description)))
        return (FALSE);

    if (!(xdr_var_string(xdrs, &qInfo->userList)))
        return (FALSE);

    if (!(xdr_var_string(xdrs, &qInfo->hostList)))
        return (FALSE);

    if (!(xdr_var_string(xdrs, &qInfo->windows)))
	return (FALSE);

    sp = qInfo->hostSpec;
    if (xdrs->x_op == XDR_DECODE)
        sp[0] = '\0';
    if (!(xdr_string(xdrs, &sp, MAX_LSB_NAME_LEN)))
        return (FALSE);

    for(i=0; i<LSF_RLIM_NLIMITS; i++) {
	if( !(xdr_int(xdrs, &qInfo->rLimits[i])))
	    return (FALSE);
    }

    qInfo->nIdx = *nIdx;
    for (i=0; i<*nIdx; i++) {
        if (! (xdr_float(xdrs, &(qInfo->loadSched[i])))
            || ! (xdr_float(xdrs, &(qInfo->loadStop[i]))))
            return (FALSE);
    }

    if (!(xdr_int(xdrs, &qInfo->priority) &&
          xdr_short(xdrs, &qInfo->nice) &&
          xdr_int(xdrs, &qInfo->userJobLimit) &&
          xdr_float(xdrs, &qInfo->procJobLimit) &&
	  xdr_int(xdrs, &qInfo->qAttrib) &&
	  xdr_int(xdrs, &qInfo->qStatus) &&
          xdr_int(xdrs, &qInfo->maxJobs) &&
          xdr_int(xdrs, &qInfo->numJobs) &&
          xdr_int(xdrs, &qInfo->numPEND) &&
          xdr_int(xdrs, &qInfo->numRUN) &&
          xdr_int(xdrs, &qInfo->numSSUSP) &&
          xdr_int(xdrs, &qInfo->numUSUSP) &&
	  xdr_int(xdrs, &qInfo->mig) &&
          xdr_int(xdrs, &qInfo->acceptIntvl) &&
          xdr_int(xdrs, &qInfo->schedDelay))) {
        return (FALSE);
    }

    if (!(xdr_var_string(xdrs, &qInfo->windowsD) &&
          xdr_var_string(xdrs, &qInfo->defaultHostSpec)))
        return (FALSE);

    if (!(xdr_int(xdrs, &qInfo->procLimit) &&
          xdr_var_string(xdrs, &qInfo->admins) &&
          xdr_var_string(xdrs, &qInfo->preCmd) &&
          xdr_var_string(xdrs, &qInfo->postCmd) &&
          xdr_var_string(xdrs, &qInfo->prepostUsername) &&
	  xdr_var_string(xdrs, &qInfo->requeueEValues) &&
          xdr_int(xdrs, &qInfo->hostJobLimit)))
        return (FALSE);

    if (!(xdr_var_string(xdrs, &qInfo->resReq) &&
          xdr_int(xdrs, &qInfo->numRESERVE) &&
          xdr_int(xdrs, &qInfo->slotHoldTime) &&
          xdr_var_string(xdrs, &qInfo->resumeCond) &&
          xdr_var_string(xdrs, &qInfo->stopCond) &&
          xdr_var_string(xdrs, &qInfo->jobStarter) &&
          xdr_var_string(xdrs, &qInfo->suspendActCmd) &&
          xdr_var_string(xdrs, &qInfo->resumeActCmd) &&
          xdr_var_string(xdrs, &qInfo->terminateActCmd)))
        return (FALSE);

    for (j=0; j < LSB_SIG_NUM ; j++) {
        if (!xdr_int(xdrs, &qInfo->sigMap[j]))
            return (FALSE);
    }

    if ( !( xdr_var_string(xdrs, &qInfo->chkpntDir) &&
 	    xdr_int (xdrs, &qInfo->chkpntPeriod) ))
	return FALSE;

    for(i=0; i<LSF_RLIM_NLIMITS; i++) {
        if( !(xdr_int(xdrs, &qInfo->defLimits[i])))
            return (FALSE);
    }

    if ( !( xdr_int (xdrs, &qInfo->minProcLimit)
        && xdr_int (xdrs, &qInfo->defProcLimit ) ) ) {
        return FALSE;
    }

    if (!(xdr_var_string(xdrs, &qInfo->userShares))) {
        return FALSE;
    }

    if (xdrs->x_op == XDR_DECODE) {
        if (qInfo->userShares && strlen(qInfo->userShares) > 0) {
            qInfo->shareAcctTree = (struct shareAcctInfoEnt *)calloc(1, sizeof(struct shareAcctInfoEnt));
            if (!qInfo->shareAcctTree) {
                return FALSE;
            }
        }
    }

    if (!(xdr_float(xdrs, &qInfo->fsFactors.cpuTimeFactor) &&
          xdr_float(xdrs, &qInfo->fsFactors.runTimeFactor) &&
          xdr_float(xdrs, &qInfo->fsFactors.runJobFactor) &&
          xdr_float(xdrs, &qInfo->fsFactors.histHours))) {
        return FALSE;
    }

    if (qInfo->shareAcctTree) {
        if (!traverseSATree(qInfo->shareAcctTree, TRAVERSE_FS_SACCTXDR, xdr_shareAcctInfoEnt, xdrs, hdr)) {
            return FALSE;
        }
    }

    if (!(xdr_var_string(xdrs, &qInfo->actionComment))) {
        return FALSE;
    }

    if (!(xdr_float(xdrs, &qInfo->jobIdle) &&
          xdr_int(xdrs, &qInfo->numIdleJobs))) {
        return FALSE;
    }

    return(TRUE);
}

bool_t
xdr_infoReq (XDR *xdrs, struct infoReq *infoReq,
                 struct LSFHeader *hdr)
{
    int i;
    size_t budget = XDR_QUERY_MEMORY_LIMIT, stringCount;
    int hasOutputFields = hdr && hdr->opCode == BATCH_OUTPUT;

    if(xdrs->x_op == XDR_FREE){
        if (infoReq->names) {
            for (i = 0; i < infoReq->numNames + 2; i++)
                FREEUP(infoReq->names[i]);
        }
        FREEUP(infoReq->names);
        FREEUP(infoReq->resReq);
        return (TRUE);
    }

    if (xdrs->x_op == XDR_DECODE) {
        infoReq->numNames = 0;
        infoReq->names = NULL;
        infoReq->resReq = NULL;
        infoReq->schema.count = 0;
    }

    if (!(xdr_int(xdrs, &(infoReq->options))))
        return (FALSE);


    if (!xdr_int(xdrs, &infoReq->numNames) ||
        infoReq->numNames < 0 || infoReq->numNames > INT_MAX - 2)
        return FALSE;
    stringCount = (size_t)infoReq->numNames + !!(infoReq->options & CHECK_HOST)
                  + !!(infoReq->options & CHECK_USER) + 1;
    if (!xdr_has_elements(xdrs, stringCount + hasOutputFields, 4) ||
        !xdr_budget_take(&budget, (size_t)infoReq->numNames + 2, sizeof(char *)))
        return FALSE;

    if (xdrs->x_op == XDR_DECODE) {
        if ((infoReq->names = calloc((size_t)infoReq->numNames + 2, sizeof(char *))) == NULL) {
            return(FALSE);
        }
    }


    for (i = 0; i < infoReq->numNames; i++)
	if (!(xdr_var_string(xdrs, &infoReq->names[i])))
	    return (FALSE);


    if (infoReq->options & CHECK_HOST) {
        if (!(xdr_var_string(xdrs, &infoReq->names[i])))
            return (FALSE);
        i++;
    }
    if (infoReq->options & CHECK_USER) {
        if (!(xdr_var_string(xdrs, &infoReq->names[i])))
            return (FALSE);
    }

    if (!xdr_var_string(xdrs, &infoReq->resReq))
        return (FALSE);
    if (hasOutputFields) {
        if (!xdr_o_schema(xdrs, &infoReq->schema, hdr->reserved == OUTPUT_HOST ? HOST_WIRE_COUNT : QUEUE_WIRE_COUNT))
            return (FALSE);
    }

    return(TRUE);

}

bool_t
xdr_hostDataReply(XDR *xdrs,
                  struct hostDataReply *hostDataReply,
                  struct LSFHeader *hdr)
{
    static __thread void *slab;
    static __thread size_t slabSize;
    const size_t nameBytes = MAXHOSTNAMELEN + 1 + 2 * (MAXLINELEN + 1);
    size_t budget = XDR_QUERY_MEMORY_LIMIT, rowBudget = XDR_QUERY_MEMORY_LIMIT;
    size_t rows, indices, words;
    int i;

    if (xdrs->x_op == XDR_FREE)
        return TRUE;

    if (!xdr_int(xdrs, &hostDataReply->numHosts) ||
        !xdr_int(xdrs, &hostDataReply->badHost) ||
        !xdr_int(xdrs, &hostDataReply->nIdx) ||
        hostDataReply->numHosts < 0 || hostDataReply->nIdx < 0)
        return FALSE;
    rows = hostDataReply->numHosts;
    indices = hostDataReply->nIdx;
    words = GET_INTNUM(indices);
    /* The legacy wire uses four load vectors and two busy maps. */
    if (!xdr_budget_take(&rowBudget, indices, 4 * sizeof(float)) ||
        !xdr_budget_take(&rowBudget, words, 2 * sizeof(int)) ||
        !xdr_has_elements(xdrs, rows, 60 + 16 * indices + 8 * words) ||
        !xdr_budget_take(&budget, rows, sizeof(struct hostInfoEnt) + nameBytes +
                         (XDR_QUERY_MEMORY_LIMIT - rowBudget)))
        return FALSE;

    if (xdrs->x_op == XDR_DECODE) {
        hostDataReply->hosts = NULL;
        if (rows) {
            size_t bytes = XDR_QUERY_MEMORY_LIMIT - budget;
            float *load;
            int *busy;
            char *names;

            if (slabSize < bytes) {
                void *next = realloc(slab, bytes);
                if (!next) {
                    lsberrno = LSBE_NO_MEM;
                    return FALSE;
                }
                slab = next;
                slabSize = bytes;
            }
            hostDataReply->hosts = slab;
            load = (float *)(hostDataReply->hosts + rows);
            busy = (int *)(load + rows * indices * 4);
            names = (char *)(busy + rows * words * 2);
            for (i = 0; i < hostDataReply->numHosts; i++) {
                struct hostInfoEnt *row = &hostDataReply->hosts[i];
                row->loadSched = load;
                row->loadStop = load + indices;
                row->realLoad = load + 2 * indices;
                row->load = load + 3 * indices;
                load += 4 * indices;
                row->busySched = busy;
                row->busyStop = busy + words;
                busy += 2 * words;
                row->host = names;
                row->windows = names + MAXHOSTNAMELEN + 1;
                row->actionComment = row->windows + MAXLINELEN + 1;
                names += nameBytes;
            }
        }
    }

    for (i = 0; i < hostDataReply->numHosts; i++) {
	if (!xdr_arrayElement(xdrs,
                              (char *)&(hostDataReply->hosts[i]),
                              hdr,
                              xdr_hostInfoEnt,
                              (char *) &hostDataReply->nIdx))
            return FALSE;
    }

    if (!xdr_int(xdrs, &(hostDataReply->flag))) {
        return FALSE;
    }

    if (xdrs->x_op == XDR_DECODE) {
        if (hostDataReply->flag & LOAD_REPLY_SHARED_RESOURCE)
            lsbSharedResConfigured_ = TRUE;
    }

    return TRUE;
}

bool_t
xdr_hostInfoEnt (XDR *xdrs, struct hostInfoEnt *hostInfoEnt,
		 struct LSFHeader *hdr, int *nIdx)
{
    char *sp = hostInfoEnt->host;
    char *wp = hostInfoEnt->windows;
    char *cmt = hostInfoEnt->actionComment;
    int i;

    if (xdrs->x_op == XDR_DECODE) {
	sp[0] = '\0';
	wp[0] = '\0';
        cmt[0] = '\0';
    }

    if (!(xdr_string(xdrs, &sp, MAXHOSTNAMELEN) &&
        xdr_float(xdrs,&hostInfoEnt->cpuFactor) &&
	xdr_string(xdrs, &wp, MAXLINELEN) &&
        xdr_int(xdrs, &hostInfoEnt->userJobLimit) &&
        xdr_int(xdrs, &hostInfoEnt->maxJobs) &&
        xdr_int(xdrs, &hostInfoEnt->numJobs) &&
        xdr_int(xdrs, &hostInfoEnt->numRUN) &&
        xdr_int(xdrs, &hostInfoEnt->numSSUSP) &&
        xdr_int(xdrs, &hostInfoEnt->numUSUSP) &&
	xdr_int(xdrs, &hostInfoEnt->hStatus) &&
	xdr_int(xdrs, &hostInfoEnt->attr) &&
        xdr_int(xdrs, &hostInfoEnt->mig) &&
        xdr_string(xdrs, &cmt, MAXLINELEN)))
        return (FALSE);

    hostInfoEnt->nIdx = *nIdx;

    for (i = 0; i < GET_INTNUM (*nIdx); i++) {
	if (!xdr_int(xdrs, &hostInfoEnt->busySched[i])
	    || !xdr_int(xdrs, &hostInfoEnt->busyStop[i]))
	    return (FALSE);
    }
    for (i = 0; i < *nIdx; i++) {
	if (!xdr_float(xdrs,&hostInfoEnt->loadSched[i]) ||
	    !xdr_float(xdrs,&hostInfoEnt->loadStop[i]))
	    return (FALSE);
    }

    for (i = 0; i < *nIdx; i++) {
        if (!xdr_float(xdrs,&hostInfoEnt->realLoad[i]))
	    return (FALSE);
	if (!xdr_float(xdrs,&hostInfoEnt->load[i]))
	    return (FALSE);
    }
    if (!xdr_int(xdrs, &hostInfoEnt->numRESERVE))
        return (FALSE);

    return(TRUE);
}

bool_t
xdr_userInfoReply (XDR *xdrs, struct userInfoReply *userInfoReply,
                 struct LSFHeader *hdr)
{
    int i;
    static __thread struct userInfoEnt *uInfo = NULL;
    static __thread int curNumUInfo = 0;
    static __thread char *mem = NULL;
    struct userInfoEnt *uInfoTmp;
    char *sp;

    if (!(xdr_int(xdrs,&(userInfoReply->numUsers))
        && xdr_int(xdrs,&(userInfoReply->badUser))))
        return (FALSE);


    if (xdrs->x_op == XDR_DECODE) {
        if (curNumUInfo < userInfoReply->numUsers) {
            uInfoTmp = (struct userInfoEnt *)
                       calloc(userInfoReply->numUsers,
                                               sizeof(struct userInfoEnt));
            if (uInfoTmp == NULL) {
                lsberrno = LSBE_NO_MEM;
                return(FALSE);
            }
            if (!(sp = malloc(userInfoReply->numUsers * MAX_LSB_NAME_LEN))) {
                free(uInfoTmp);
                lsberrno = LSBE_NO_MEM;
                return(FALSE);
            }
            if (uInfo != NULL){
                free(mem);
                free(uInfo);
            }
            uInfo = uInfoTmp;
            curNumUInfo = userInfoReply->numUsers;
	    mem = sp;
            for ( i = 0; i < userInfoReply->numUsers; i++ ){
                uInfo[i].user = sp;
                sp += MAX_LSB_NAME_LEN;
            }
        }
        userInfoReply->users = uInfo;
    }

    for (i = 0; i < userInfoReply->numUsers; i++ )
        if (!xdr_arrayElement(xdrs, (char *)&(userInfoReply->users[i]), hdr,
                              xdr_userInfoEnt)) {
            return (FALSE);
        }

    return (TRUE);

}

bool_t
xdr_userInfoEnt (XDR *xdrs, struct userInfoEnt *userInfoEnt,
                 struct LSFHeader *hdr)
{
    char *sp;

    sp = userInfoEnt->user;
    if (xdrs->x_op == XDR_DECODE)
	sp[0] = '\0';

    if (!(xdr_string(xdrs, &sp, MAX_LSB_NAME_LEN) &&
        xdr_float(xdrs, &userInfoEnt->procJobLimit) &&
        xdr_int(xdrs, &userInfoEnt->maxJobs) &&
        xdr_int(xdrs, &userInfoEnt->maxPendJobs) &&
        xdr_int(xdrs, &userInfoEnt->maxPendSlots) &&
        xdr_int(xdrs, &userInfoEnt->numStartJobs)))

        return (FALSE);


    if (!(xdr_int(xdrs, &userInfoEnt->numJobs) &&
            xdr_int(xdrs, &userInfoEnt->numPEND) &&
            xdr_int(xdrs, &userInfoEnt->numPENDJobs) &&
            xdr_int(xdrs, &userInfoEnt->numRUN) &&
            xdr_int(xdrs, &userInfoEnt->numSSUSP) &&
            xdr_int(xdrs, &userInfoEnt->numUSUSP)))
        return (FALSE);

    if (!xdr_int(xdrs, &userInfoEnt->numRESERVE))
        return (FALSE);

    return(TRUE);
}


bool_t
xdr_jobPeekReq (XDR *xdrs, struct jobPeekReq *jobPeekReq, struct LSFHeader *hdr)
{

    int jobArrId, jobArrElemId;

    if (xdrs->x_op == XDR_ENCODE) {
	jobId64To32(jobPeekReq->jobId, &jobArrId, &jobArrElemId);
    }
    if (!xdr_int(xdrs, &jobArrId))
        return (FALSE);

    if (!xdr_int(xdrs, &jobArrElemId)) {
        return (FALSE);
    }

    if (xdrs->x_op == XDR_DECODE) {
	jobId32To64(&jobPeekReq->jobId,jobArrId,jobArrElemId);
    }

    return(TRUE);
}

bool_t
xdr_jobPeekReply (XDR *xdrs, struct jobPeekReply *jobPeekReply,
		 struct LSFHeader *hdr)
{
    static char outFile[MAXFILENAMELEN];

    if (xdrs->x_op == XDR_DECODE) {
        outFile [0] = '\0';
        jobPeekReply->outFile = outFile;
    }

    if (!xdr_string(xdrs, &(jobPeekReply->outFile), MAXFILENAMELEN))
        return (FALSE);


    if (!(xdr_var_string(xdrs, &jobPeekReply->pSpoolDir))) {
        return(FALSE);
    }

    return(TRUE);
}


bool_t
xdr_groupInfoReply (XDR *xdrs, struct groupInfoReply *groupInfoReply,
		    struct LSFHeader *hdr)
{
    int i, j;

    if (xdrs->x_op == XDR_FREE) {
        for (i = 0; i < groupInfoReply->numGroups; i++) {
            FREEUP(groupInfoReply->groups[i].group);
            FREEUP(groupInfoReply->groups[i].memberList);
            for (j = 0; j < groupInfoReply->groups[i].numUserShares; j++) {
                FREEUP(groupInfoReply->groups[i].userShares[j].name);
            }
            FREEUP(groupInfoReply->groups->userShares);
        }
        FREEUP(groupInfoReply->groups);
        groupInfoReply->numGroups = 0;
        return(TRUE);
    }


    if (xdrs->x_op == XDR_DECODE) {
        groupInfoReply->numGroups = 0;
        groupInfoReply->groups = NULL;
    }


    if (!xdr_int(xdrs, &(groupInfoReply->numGroups))) {
        return (FALSE);
    }


    if (xdrs->x_op == XDR_DECODE &&  groupInfoReply->numGroups != 0) {
        groupInfoReply->groups = (struct groupInfoEnt *)calloc(groupInfoReply->numGroups, sizeof(struct groupInfoEnt));
        if (groupInfoReply->groups == NULL) {
            return (FALSE);
        }
    }


    for (i = 0; i < groupInfoReply->numGroups; i++) {
        if (!xdr_arrayElement(xdrs,
                              (char *)&(groupInfoReply->groups[i]),
                              hdr,
                              xdr_groupInfoEnt)) {
            return (FALSE);
        }
    }

    if (xdrs->x_op == XDR_FREE) {
        FREEUP(groupInfoReply->groups);
    }

    return (TRUE);
}


bool_t
xdr_groupInfoEnt (XDR *xdrs, struct groupInfoEnt *gInfo,
		  struct LSFHeader *hdr)
{
    int i;
    if (xdrs->x_op == XDR_DECODE) {
        gInfo->group = NULL;
        gInfo->memberList = NULL;
        gInfo->numUserShares = 0;
        gInfo->userShares = NULL;
    }


    if (!xdr_var_string(xdrs, &(gInfo->group))
        || !xdr_var_string(xdrs, &(gInfo->memberList))
        || !xdr_int(xdrs, &(gInfo->numUserShares))) {
        return(FALSE);
    }

    if (xdrs->x_op == XDR_DECODE) {
        gInfo->userShares = (struct userShares *)calloc(gInfo->numUserShares, sizeof(struct userShares));
        if (! gInfo->userShares) {
            gInfo->numUserShares = 0;
            return(FALSE);
        }
    }

    for (i = 0; i < gInfo->numUserShares; i++) {
        if (!xdr_var_string(xdrs, &(gInfo->userShares[i].name)) 
            || !xdr_int(xdrs, &(gInfo->userShares[i].share))) {
            return(FALSE);
        }
    }

    if (xdrs->x_op == XDR_FREE) {
        FREEUP(gInfo->group);
        FREEUP(gInfo->memberList);
    }

    return (TRUE);

}

bool_t
xdr_controlReq (XDR *xdrs, struct controlReq *controlReq,
                  struct LSFHeader *hdr)
{
    static char *sp = NULL;
    static char *msg = NULL;
    static int first = TRUE;

    if (xdrs->x_op == XDR_DECODE) {
        if (first == TRUE) {
             sp = (char *)malloc(MAXHOSTNAMELEN);
             if (sp == NULL)
                 return (FALSE);

             msg = (char *)calloc(MAXLINELEN, sizeof(char));
             if (msg == NULL)
                 return (FALSE);

             first = FALSE;
        }
        controlReq->name = sp;
        controlReq->msg = msg;
        sp[0] = '\0';
        msg[0] = '\0';
    } else {
        if (!first) {
            FREEUP(sp);
            FREEUP(msg);
            first = TRUE;
        }
        if (controlReq->name == NULL) {
            sp = "";
        } else {
            sp = controlReq->name;
        }
        if (controlReq->msg == NULL) {
            msg = "";
        } else {
            msg = controlReq->msg;
        }
    }
    if (!(xdr_int(xdrs, &controlReq->opCode) &&
	  xdr_string(xdrs, &sp, MAXHOSTNAMELEN) &&
          xdr_string(xdrs, &msg, MAXLINELEN)))
	return FALSE;

    return TRUE;
}

bool_t
xdr_jobSwitchReq (XDR *xdrs, struct jobSwitchReq *jobSwitchReq,
		struct LSFHeader *hdr)
{
    char *sp;
    int jobArrId, jobArrElemId;

    sp = jobSwitchReq->queue;
    if (xdrs->x_op == XDR_DECODE)
	sp[0] = '\0';

    if (xdrs->x_op == XDR_ENCODE) {
	jobId64To32(jobSwitchReq->jobId, &jobArrId, &jobArrElemId);
    }
    if ( !(xdr_int(xdrs, &jobArrId) &&
	   xdr_string(xdrs, &sp, MAX_LSB_NAME_LEN)))
	return (FALSE);
    if (!xdr_int(xdrs, &jobArrElemId)) {
        return (FALSE);
    }

    if (xdrs->x_op == XDR_DECODE) {
	jobId32To64(&jobSwitchReq->jobId,jobArrId,jobArrElemId);
    }
    return(TRUE);
}

bool_t
xdr_jobMoveReq (XDR *xdrs, struct jobMoveReq *jobMoveReq, struct LSFHeader *hdr)
{
    int jobArrId, jobArrElemId;

    if (xdrs->x_op == XDR_ENCODE) {
	jobId64To32(jobMoveReq->jobId, &jobArrId, &jobArrElemId);
    }
    if ( !(xdr_int(xdrs,&(jobMoveReq->opCode)) &&
  	  xdr_int(xdrs, &jobArrId) &&
	  xdr_int(xdrs, &(jobMoveReq->position))) )
	return (FALSE);
    if (!xdr_int(xdrs, &jobArrElemId)) {
        return (FALSE);
    }

    if (xdrs->x_op == XDR_DECODE) {
	jobId32To64(&jobMoveReq->jobId,jobArrId,jobArrElemId);
    }
    return(TRUE);
}

bool_t
xdr_migReq (XDR *xdrs, struct migReq *req, struct LSFHeader *hdr)
{
    char *sp;
    int i;
    int jobArrId, jobArrElemId;

    if (xdrs->x_op == XDR_ENCODE) {
	jobId64To32(req->jobId, &jobArrId, &jobArrElemId);
    }
    if (!(xdr_int(xdrs, &jobArrId) &&
	  xdr_int(xdrs, &req->options)))
	return (FALSE);

    if (!xdr_int(xdrs, &req->numAskedHosts))
        return (FALSE);

    if (xdrs->x_op == XDR_DECODE && req->numAskedHosts > 0) {
	req->askedHosts = (char **)
	    calloc(req->numAskedHosts, sizeof (char *));
	if (req->askedHosts == NULL)
	    return (FALSE);
	for (i = 0; i < req->numAskedHosts; i++) {
	    req->askedHosts[i] = calloc (1, MAXHOSTNAMELEN);
	    if (req->askedHosts[i] == NULL) {
		while (i--)
		    free(req->askedHosts[i]);
		free(req->askedHosts);
		return (FALSE);
	    }
	}
    }


    for (i = 0; i < req->numAskedHosts; i++) {
        sp = req->askedHosts[i];
        if (xdrs->x_op == XDR_DECODE)
            sp[0] = '\0';
        if (!xdr_string(xdrs, &sp, MAXHOSTNAMELEN)) {
	    for (i = 0; i < req->numAskedHosts; i++)
		free(req->askedHosts[i]);
	    free(req->askedHosts);
	    return (FALSE);
	}
    }
    if (!xdr_int(xdrs, &jobArrElemId)) {
        return (FALSE);
    }

    if (xdrs->x_op == XDR_DECODE) {
	jobId32To64(&req->jobId,jobArrId,jobArrElemId);
    }

    return(TRUE);
}



bool_t
xdr_xFile(XDR *xdrs, struct xFile *xf, struct LSFHeader *hdr)
{
    char *sp;
    /*
    * struct xFile contains no pointer members, so its fields must not be
    * freed individually. The memory referenced by xf must be freed by its owner.
    */
    if(xdrs->x_op == XDR_FREE)
        return (TRUE);
    if (xdrs->x_op == XDR_DECODE) {
	xf->subFn[0] = '\0';
	xf->execFn[0] = '\0';
    }
    sp = xf->subFn;

    if (!xdr_string(xdrs, &sp, MAXFILENAMELEN))
	return (FALSE);

    sp = xf->execFn;
    if (!xdr_string(xdrs, &sp, MAXFILENAMELEN))
	return (FALSE);

    if (!xdr_int(xdrs, &xf->options))
	return (FALSE);

    return (TRUE);
}


static int
allocLoadIdx(float **loadSched, float **loadStop, int *outSize, int size)
{
    if (*loadSched)
	free(*loadSched);
    if (*loadStop)
	free(*loadStop);

    *outSize = 0;

    if ((*loadSched = (float *) calloc(size, sizeof(float))) == NULL)
	return (-1);

    if ((*loadStop = (float *) calloc(size, sizeof(float))) == NULL)
	return (-1);

    *outSize = size;
    return (0);
}


bool_t
xdr_lsbShareResourceInfoReply(XDR *xdrs,
                struct  lsbShareResourceInfoReply *lsbShareResourceInfoReply,
	        struct LSFHeader *hdr)
{
    int i, status;

    if (xdrs->x_op == XDR_DECODE) {
	lsbShareResourceInfoReply->numResources = 0;
	lsbShareResourceInfoReply->resources = NULL;
    }
    if (!(xdr_int(xdrs, &lsbShareResourceInfoReply->numResources)
         && xdr_int(xdrs, &lsbShareResourceInfoReply->badResource)))
	return FALSE;

    if (xdrs->x_op == XDR_DECODE &&  lsbShareResourceInfoReply->numResources > 0) {
        if ((lsbShareResourceInfoReply->resources = (struct lsbSharedResourceInfo *)
             malloc (lsbShareResourceInfoReply->numResources
			* sizeof (struct lsbSharedResourceInfo))) == NULL) {
            lserrno = LSE_MALLOC;
            return FALSE;
        }
    }
    for (i = 0; i < lsbShareResourceInfoReply->numResources; i++) {
	status = xdr_arrayElement(xdrs,
		    (char *)&lsbShareResourceInfoReply->resources[i],
		    hdr,
		    xdr_lsbSharedResourceInfo);
	if (! status) {
	    lsbShareResourceInfoReply->numResources = i;

            return FALSE;
        }
    }
    if (xdrs->x_op == XDR_FREE && lsbShareResourceInfoReply->numResources > 0) {
	FREEUP(lsbShareResourceInfoReply->resources);
	lsbShareResourceInfoReply->numResources = 0;
    }
    return TRUE;
}


static bool_t
xdr_lsbSharedResourceInfo (XDR *xdrs, struct
                           lsbSharedResourceInfo *lsbSharedResourceInfo,
			   struct LSFHeader *hdr)
{
    int i, status;

    if (xdrs->x_op == XDR_DECODE) {
	lsbSharedResourceInfo->resourceName = NULL;
	lsbSharedResourceInfo->instances = NULL;
	lsbSharedResourceInfo->nInstances = 0;
    }
    if (!(xdr_var_string (xdrs, &lsbSharedResourceInfo->resourceName) &&
          xdr_int(xdrs, &lsbSharedResourceInfo->nInstances)))
        return (FALSE);

    if (xdrs->x_op == XDR_DECODE &&  lsbSharedResourceInfo->nInstances > 0) {
        if ((lsbSharedResourceInfo->instances =
             (struct lsbSharedResourceInstance *) malloc (lsbSharedResourceInfo->nInstances * sizeof (struct lsbSharedResourceInstance))) == NULL) {
            lserrno = LSE_MALLOC;
            return FALSE;
        }
    }
    for (i = 0; i < lsbSharedResourceInfo->nInstances; i++) {
	status = xdr_arrayElement(xdrs,
		    (char *)&lsbSharedResourceInfo->instances[i],
		    hdr,
		    xdr_lsbShareResourceInstance);
	if (! status) {
	    lsbSharedResourceInfo->nInstances = i;
            return FALSE;
        }
    }
    if (xdrs->x_op == XDR_FREE && lsbSharedResourceInfo->nInstances > 0) {
	FREEUP (lsbSharedResourceInfo->instances);
	lsbSharedResourceInfo->nInstances = 0;
    }
    return TRUE;
}

static bool_t
xdr_lsbShareResourceInstance (XDR *xdrs,
                           struct  lsbSharedResourceInstance *instance,
			   struct LSFHeader *hdr)
{

    if (xdrs->x_op == XDR_DECODE) {
	instance->totalValue = NULL;
        instance->rsvValue = NULL;
	instance->hostList = NULL;
	instance->nHosts = 0;
    }
    if (!(xdr_var_string (xdrs, &instance->totalValue)
        && xdr_var_string (xdrs, &instance->rsvValue)
        && xdr_int(xdrs, &instance->nHosts)))
        return (FALSE);

    if (xdrs->x_op == XDR_DECODE &&  instance->nHosts > 0) {
        if ((instance->hostList = (char **)
		   malloc (instance->nHosts * sizeof (char *))) == NULL) {
            lserrno = LSE_MALLOC;
            return FALSE;
        }
    }
    if (! xdr_array_string(xdrs, instance->hostList,
	       MAXHOSTNAMELEN, instance->nHosts)) {
        if (xdrs->x_op == XDR_DECODE) {
	    FREEUP(instance->hostList);
	    instance->nHosts = 0;
        }
	return (FALSE);
    }
    if (xdrs->x_op == XDR_FREE && instance->nHosts > 0) {
	FREEUP (instance->hostList);
	instance->nHosts = 0;
    }
    return TRUE;
}

bool_t
xdr_runJobReq(XDR*                   xdrs,
	      struct runJobRequest*  runJobRequest,
	      struct LSFHeader*      lsfHeader)
{
    int i;
    int jobArrId, jobArrElemId;

    if (xdrs->x_op == XDR_ENCODE) {
	jobId64To32(runJobRequest->jobId, &jobArrId, &jobArrElemId);
    }
    if (!xdr_int(xdrs, &(runJobRequest->numHosts)) ||
	!xdr_int(xdrs, &jobArrId) ||
	!xdr_int(xdrs, &(runJobRequest->options))) {
	return(FALSE);
    }


    if (xdrs->x_op == XDR_DECODE) {
	runJobRequest->hostname = (char **)calloc(runJobRequest->numHosts,
					      sizeof(char *));
	if (runJobRequest->hostname == NULL)
	    return(FALSE);
    }

    for (i = 0; i < runJobRequest->numHosts; i++) {
	if (!xdr_var_string(xdrs, &(runJobRequest->hostname[i]))) {
	    return(FALSE);
	}
    }

    if (!xdr_int(xdrs, &jobArrElemId)) {
        return (FALSE);
    }

    if (xdrs->x_op == XDR_DECODE) {
	jobId32To64(&runJobRequest->jobId,jobArrId,jobArrElemId);
    }
    if (xdrs->x_op == XDR_FREE) {
	runJobRequest->numHosts = 0;
	FREEUP(runJobRequest->hostname);
    }

    return(TRUE);
}

bool_t
xdr_jobAttrReq(XDR *xdrs, struct jobAttrInfoEnt *jobAttr, struct LSFHeader *hdr)
{
    char *sp = jobAttr->hostname;

    int jobArrId, jobArrElemId;

    if (xdrs->x_op == XDR_ENCODE) {
	jobId64To32(jobAttr->jobId, &jobArrId, &jobArrElemId);
    }
    if (!xdr_int(xdrs, &jobArrId)) {
        return(FALSE);
    }
    if (!(xdr_u_short(xdrs, &(jobAttr->port))
	&& xdr_string(xdrs, &sp, MAXHOSTNAMELEN))) {
	return(FALSE);
    }

    if (!xdr_int(xdrs, &jobArrElemId)) {
        return (FALSE);
    }

    if (xdrs->x_op == XDR_DECODE) {
	jobId32To64(&jobAttr->jobId,jobArrId,jobArrElemId);
    }

    return(TRUE);
}

static int xdrsize_shareAcctInfoEnt(struct shareAcctInfoEnt *node, int *size) {
    *size += ALIGNWORD_(sizeof(struct shareAcctInfoEnt));
    *size += getXdrStrlen(node->name);
    return 1;
}

static bool_t xdr_shareAcctInfoEnt(struct shareAcctInfoEnt *sa, XDR *xdrs,
                                   struct LSFHeader *hdr) {
    
    if (!(xdr_var_string(xdrs, &sa->name)))
        return (FALSE);

    if (!(xdr_int(xdrs, &sa->share) && 
          xdr_float(xdrs, &sa->priority) &&
          xdr_int(xdrs, &sa->numStartJobs) &&
          xdr_int(xdrs, &sa->nChildShareAcct) &&
          xdr_float(xdrs, &sa->cpuTime) &&
          xdr_float(xdrs, &sa->runTime))) {
        return (FALSE);
    }

    if (xdrs->x_op == XDR_DECODE && sa->nChildShareAcct > 0) {
        sa->childShareAccts = (struct shareAcctInfoEnt *)calloc(sa->nChildShareAcct, sizeof(struct shareAcctInfoEnt));
        if (!sa->childShareAccts) {
            return (FALSE);
        }
    }
    return TRUE;
}

int
xdrsize_QueueInfoReply(struct queueInfoReply * qInfoReply)
{
    int len;
    int i;
    int shareLen;

    len = 0;

    for (i = 0; i < qInfoReply->numQueues; i++) {
        shareLen = 0;
        len += getXdrStrlen(qInfoReply->queues[i].description)
            + getXdrStrlen(qInfoReply->queues[i].windows)
            + getXdrStrlen(qInfoReply->queues[i].userList)
            + getXdrStrlen(qInfoReply->queues[i].hostList)
            + getXdrStrlen(qInfoReply->queues[i].defaultHostSpec)
            + getXdrStrlen(qInfoReply->queues[i].hostSpec)
            + getXdrStrlen(qInfoReply->queues[i].windowsD)
            + getXdrStrlen(qInfoReply->queues[i].admins)
            + getXdrStrlen(qInfoReply->queues[i].preCmd)
            + getXdrStrlen(qInfoReply->queues[i].postCmd)
            + getXdrStrlen(qInfoReply->queues[i].prepostUsername)
            + getXdrStrlen(qInfoReply->queues[i].requeueEValues)
            + getXdrStrlen(qInfoReply->queues[i].resReq)
            + getXdrStrlen(qInfoReply->queues[i].resumeCond)
            + getXdrStrlen(qInfoReply->queues[i].stopCond)
            + getXdrStrlen(qInfoReply->queues[i].jobStarter)
            + getXdrStrlen(qInfoReply->queues[i].suspendActCmd)
            + getXdrStrlen(qInfoReply->queues[i].resumeActCmd)
            + getXdrStrlen(qInfoReply->queues[i].terminateActCmd)
            + getXdrStrlen(qInfoReply->queues[i].chkpntDir)
            + getXdrStrlen(qInfoReply->queues[i].userShares)
            + getXdrStrlen(qInfoReply->queues[i].actionComment);
        if (qInfoReply->queues[i].shareAcctTree) {
            traverseSATree(qInfoReply->queues[i].shareAcctTree, TRAVERSE_FS_SIZE, xdrsize_shareAcctInfoEnt, &shareLen);
            len += shareLen;
        }
    }
    len += ALIGNWORD_(sizeof(struct queueInfoReply)
                      + qInfoReply->numQueues * (sizeof(struct queueInfoEnt)+ MAX_LSB_NAME_LEN + qInfoReply->nIdx*2*sizeof(float))
                      + qInfoReply->numQueues * NET_INTSIZE_);

    return len;
}

/********************************************************************************
 * XDR handlers for resource limit info request/reply
 ********************************************************************************/

bool_t
xdr_rsrcLimitInfoReq(XDR *xdrs, struct rsrcLimitInfoReq *req,
                    struct LSFHeader *hdr)
{
    int i;

    if (xdrs->x_op == XDR_FREE) {
        if (req->names) {
            for (i = 0; i < req->numNames; i++)
                FREEUP(req->names[i]);
            FREEUP(req->names);
        }
        FREEUP(req->queue);
        FREEUP(req->user);
        FREEUP(req->project);
        FREEUP(req->hosts);
        return TRUE;
    }

    if (!xdr_int(xdrs, &req->options))
        return FALSE;
    if (!xdr_int(xdrs, &req->numNames))
        return FALSE;

    if (xdrs->x_op == XDR_DECODE) {
        if (req->numNames > 0) {
            if ((req->names = (char **)calloc(req->numNames, sizeof(char *))) == NULL)
                return FALSE;
        } else {
            req->names = NULL;
        }
    }

    for (i = 0; i < req->numNames; i++) {
        if (!xdr_var_string(xdrs, &req->names[i]))
            return FALSE;
    }

    if (!xdr_var_string(xdrs, &req->queue))
        return FALSE;
    if (!xdr_var_string(xdrs, &req->user))
        return FALSE;
    if (!xdr_var_string(xdrs, &req->project))
        return FALSE;
    if (!xdr_var_string(xdrs, &req->hosts))
        return FALSE;

    return TRUE;
}

static bool_t
xdr_rlimitConsumerEnt(XDR *xdrs, struct rlimitConsumerEnt *ent,
                      struct LSFHeader *hdr)
{
    if (!xdr_int(xdrs, &ent->type))
        return FALSE;
    if (!xdr_var_string(xdrs, &ent->value))
        return FALSE;
    return TRUE;
}

static bool_t
xdr_rlimitResourceEnt(XDR *xdrs, struct rlimitResourceEnt *ent,
                      struct LSFHeader *hdr)
{
    if (!xdr_var_string(xdrs, &ent->resName))
        return FALSE;
    if (!xdr_int(xdrs, &ent->type))
        return FALSE;
    if (!xdr_float(xdrs, &ent->value))
        return FALSE;
    if (!xdr_int(xdrs, &ent->isPercent))
        return FALSE;
    if (!xdr_float(xdrs, &ent->used))
        return FALSE;
    return TRUE;
}

static bool_t
xdr_rlimitEnt(XDR *xdrs, struct rlimitEnt *ent, struct LSFHeader *hdr)
{
    int i;

    if (!xdr_var_string(xdrs, &ent->name))
        return FALSE;
    if (!xdr_int(xdrs, &ent->nConsumers))
        return FALSE;

    if (xdrs->x_op == XDR_DECODE) {
        if (ent->nConsumers > 0) {
            ent->consumers = (struct rlimitConsumerEnt *)calloc(ent->nConsumers,
                                sizeof(struct rlimitConsumerEnt));
            if (!ent->consumers)
                return FALSE;
        } else {
            ent->consumers = NULL;
        }
    }

    for (i = 0; i < ent->nConsumers; i++) {
        if (!xdr_rlimitConsumerEnt(xdrs, &ent->consumers[i], hdr))
            return FALSE;
    }

    if (!xdr_int(xdrs, &ent->nResources))
        return FALSE;

    if (xdrs->x_op == XDR_DECODE) {
        if (ent->nResources > 0) {
            ent->resources = (struct rlimitResourceEnt *)calloc(ent->nResources,
                                sizeof(struct rlimitResourceEnt));
            if (!ent->resources)
                return FALSE;
        } else {
            ent->resources = NULL;
        }
    }

    for (i = 0; i < ent->nResources; i++) {
        if (!xdr_rlimitResourceEnt(xdrs, &ent->resources[i], hdr))
            return FALSE;
    }

    if (!xdr_var_string(xdrs, &ent->desc))
        return FALSE;

    if (xdrs->x_op == XDR_FREE) {
        FREEUP(ent->consumers);
        FREEUP(ent->resources);
    }

    return TRUE;
}

bool_t
xdr_rsrcLimitInfoReply(XDR *xdrs, struct rsrcLimitInfoReply *reply,
                      struct LSFHeader *hdr)
{
    int i;

    if (!xdr_int(xdrs, &reply->numLimits))
        return FALSE;

    if (xdrs->x_op == XDR_DECODE) {
        if (reply->numLimits > 0) {
            reply->limits = (struct rlimitEnt *)calloc(reply->numLimits,
                            sizeof(struct rlimitEnt));
            if (!reply->limits)
                return FALSE;
        } else {
            reply->limits = NULL;
        }
    }

    for (i = 0; i < reply->numLimits; i++) {
        if (!xdr_rlimitEnt(xdrs, &reply->limits[i], hdr))
            return FALSE;
    }

    if (xdrs->x_op == XDR_FREE) {
        FREEUP(reply->limits);
    }

    return TRUE;
}

int
xdrsize_RsrcLimitInfoReply(struct rsrcLimitInfoReply *reply)
{
    int len = 0;
    int i, j;

    len += ALIGNWORD_(sizeof(struct rsrcLimitInfoReply));
    len += reply->numLimits * ALIGNWORD_(sizeof(struct rlimitEnt));

    for (i = 0; i < reply->numLimits; i++) {
        len += getXdrStrlen(reply->limits[i].name);
        len += getXdrStrlen(reply->limits[i].desc);
        len += reply->limits[i].nConsumers * ALIGNWORD_(sizeof(struct rlimitConsumerEnt));
        for (j = 0; j < reply->limits[i].nConsumers; j++) {
            len += getXdrStrlen(reply->limits[i].consumers[j].value);
        }
        len += reply->limits[i].nResources * ALIGNWORD_(sizeof(struct rlimitResourceEnt));
        for (j = 0; j < reply->limits[i].nResources; j++) {
            len += getXdrStrlen(reply->limits[i].resources[j].resName);
        }
    }

    return len;
}

/* Compact decoders own their arrays and strings. XDR_FREE is valid after
 * every partial decode and never releases legacy decoder scratch storage. */
static bool_t
xdr_o_hostLoad(XDR *xdrs, void *value)
{
    struct hostInfoEnt *row = value;
    int j;
    if (xdrs->x_op == XDR_FREE) {
        FREEUP(row->load);
        FREEUP(row->realLoad);
        FREEUP(row->busySched);
        FREEUP(row->busyStop);
        return TRUE;
    }
    if (!row->nIdx)
        return TRUE;
    if (xdrs->x_op == XDR_DECODE) {
        row->load = calloc(row->nIdx, sizeof(float));
        row->realLoad = calloc(row->nIdx, sizeof(float));
        row->busySched = calloc(GET_INTNUM(row->nIdx), sizeof(int));
        row->busyStop = calloc(GET_INTNUM(row->nIdx), sizeof(int));
        if (!row->load || !row->realLoad || !row->busySched || !row->busyStop)
            return FALSE;
    }
    for (j = 0; j < row->nIdx; j++)
        if (!xdr_float(xdrs, &row->load[j]) ||
            !xdr_float(xdrs, &row->realLoad[j])) return FALSE;
    for (j = 0; j < GET_INTNUM(row->nIdx); j++)
        if (!xdr_int(xdrs, &row->busySched[j]) ||
            !xdr_int(xdrs, &row->busyStop[j])) return FALSE;
    return TRUE;
}

static const struct xdr_o_field xdr_o_hostFields[HOST_WIRE_COUNT] = {
    [HOST_OUTPUT_HOST_NAME] = {offsetof(struct hostInfoEnt, host), XDR_O_STRING},
    [HOST_OUTPUT_STATUS] = {offsetof(struct hostInfoEnt, hStatus), XDR_O_INT},
    [HOST_OUTPUT_JL_U] = {offsetof(struct hostInfoEnt, userJobLimit), XDR_O_INT},
    [HOST_OUTPUT_MAX] = {offsetof(struct hostInfoEnt, maxJobs), XDR_O_INT},
    [HOST_OUTPUT_NJOBS] = {offsetof(struct hostInfoEnt, numJobs), XDR_O_INT},
    [HOST_OUTPUT_RUN] = {offsetof(struct hostInfoEnt, numRUN), XDR_O_INT},
    [HOST_OUTPUT_SSUSP] = {offsetof(struct hostInfoEnt, numSSUSP), XDR_O_INT},
    [HOST_OUTPUT_USUSP] = {offsetof(struct hostInfoEnt, numUSUSP), XDR_O_INT},
    [HOST_OUTPUT_RSV] = {offsetof(struct hostInfoEnt, numRESERVE), XDR_O_INT},
    [HOST_OUTPUT_DISPATCH_WINDOW] = {offsetof(struct hostInfoEnt, windows), XDR_O_STRING},
    [HOST_OUTPUT_LOAD] = {0, XDR_O_CUSTOM, xdr_o_hostLoad},
};

bool_t
xdr_o_hostOutputReply(XDR *xdrs, struct hostDataReply *reply, struct LSFHeader *hdr)
{
    int i, hasLoad;
    size_t budget = XDR_QUERY_MEMORY_LIMIT, loadBudget = XDR_QUERY_MEMORY_LIMIT;
    size_t columns, wireLoad = 0;
    (void)hdr;
    if (xdrs->x_op == XDR_FREE) {
        if (reply->hosts)
            for (i = 0; i < reply->numHosts; i++)
                xdr_o_members(xdrs, &reply->hosts[i], &reply->schema, xdr_o_hostFields);
        FREEUP(reply->hosts);
        reply->numHosts = 0;
        return TRUE;
    }
    if (!xdr_o_schema(xdrs, &reply->schema, HOST_WIRE_COUNT) ||
        !xdr_int(xdrs, &reply->numHosts) ||
        !xdr_int(xdrs, &reply->badHost) ||
        reply->numHosts < 0)
        return FALSE;
    if (!xdr_int(xdrs, &reply->nIdx) || reply->nIdx < 0)
        return FALSE;
    hasLoad = output_has(&reply->schema, HOST_OUTPUT_LOAD);
    if (!hasLoad && reply->nIdx)
        return FALSE;
    if (reply->nIdx) {
        if (!xdr_budget_take(&loadBudget, reply->nIdx, 2 * sizeof(float)) ||
            !xdr_budget_take(&loadBudget, GET_INTNUM(reply->nIdx), 2 * sizeof(int)))
            return FALSE;
        wireLoad = 8 * ((size_t)reply->nIdx + GET_INTNUM(reply->nIdx));
    }
    columns = reply->schema.count - hasLoad;
    if (!xdr_has_elements(xdrs, reply->numHosts, columns * 4 + wireLoad) ||
        !xdr_budget_take(&budget, reply->numHosts,
                         sizeof(struct hostInfoEnt) + (XDR_QUERY_MEMORY_LIMIT - loadBudget)))
        return FALSE;
    if (xdrs->x_op == XDR_DECODE && reply->numHosts) {
        reply->hosts = calloc(reply->numHosts, sizeof(struct hostInfoEnt));
        if (!reply->hosts) return FALSE;
    }
    for (i = 0; i < reply->numHosts; i++) {
        struct hostInfoEnt *row = &reply->hosts[i];
        row->nIdx = reply->nIdx;
        if (!xdr_o_members(xdrs, row, &reply->schema, xdr_o_hostFields))
            return FALSE;
    }
    return TRUE;
}

static const struct xdr_o_field xdr_o_queueFields[QUEUE_WIRE_COUNT] = {
    [QUEUE_OUTPUT_QUEUE_NAME] = {offsetof(struct queueInfoEnt, queue), XDR_O_STRING},
    [QUEUE_OUTPUT_DESCRIPTION] = {offsetof(struct queueInfoEnt, description), XDR_O_STRING},
    [QUEUE_OUTPUT_PRIORITY] = {offsetof(struct queueInfoEnt, priority), XDR_O_INT},
    [QUEUE_OUTPUT_STATUS] = {offsetof(struct queueInfoEnt, qStatus), XDR_O_INT},
    [QUEUE_OUTPUT_MAX] = {offsetof(struct queueInfoEnt, maxJobs), XDR_O_INT},
    [QUEUE_OUTPUT_JL_U] = {offsetof(struct queueInfoEnt, userJobLimit), XDR_O_INT},
    [QUEUE_OUTPUT_JL_P] = {offsetof(struct queueInfoEnt, procJobLimit), XDR_O_FLOAT},
    [QUEUE_OUTPUT_JL_H] = {offsetof(struct queueInfoEnt, hostJobLimit), XDR_O_INT},
    [QUEUE_OUTPUT_NJOBS] = {offsetof(struct queueInfoEnt, numJobs), XDR_O_INT},
    [QUEUE_OUTPUT_PEND] = {offsetof(struct queueInfoEnt, numPEND), XDR_O_INT},
    [QUEUE_OUTPUT_RUN] = {offsetof(struct queueInfoEnt, numRUN), XDR_O_INT},
    [QUEUE_OUTPUT_RSV] = {offsetof(struct queueInfoEnt, numRESERVE), XDR_O_INT},
    [QUEUE_OUTPUT_USUSP] = {offsetof(struct queueInfoEnt, numUSUSP), XDR_O_INT},
    [QUEUE_OUTPUT_SSUSP] = {offsetof(struct queueInfoEnt, numSSUSP), XDR_O_INT},
    [QUEUE_OUTPUT_NICE] = {offsetof(struct queueInfoEnt, nice), XDR_O_SHORT},
    [QUEUE_OUTPUT_HOSTS] = {offsetof(struct queueInfoEnt, hostList), XDR_O_STRING},
    [QUEUE_OUTPUT_RES_REQ] = {offsetof(struct queueInfoEnt, resReq), XDR_O_STRING},
    [QUEUE_OUTPUT_MAX_CORELIMIT] = {offsetof(struct queueInfoEnt, rLimits[LSF_RLIMIT_CORE]), XDR_O_INT},
    [QUEUE_OUTPUT_MAX_CPULIMIT] = {offsetof(struct queueInfoEnt, rLimits[LSF_RLIMIT_CPU]), XDR_O_INT},
    [QUEUE_OUTPUT_DEFAULT_CPULIMIT] = {offsetof(struct queueInfoEnt, defLimits[LSF_RLIMIT_CPU]), XDR_O_INT},
    [QUEUE_OUTPUT_MAX_DATALIMIT] = {offsetof(struct queueInfoEnt, rLimits[LSF_RLIMIT_DATA]), XDR_O_INT},
    [QUEUE_OUTPUT_DEFAULT_DATALIMIT] = {offsetof(struct queueInfoEnt, defLimits[LSF_RLIMIT_DATA]), XDR_O_INT},
    [QUEUE_OUTPUT_MAX_FILELIMIT] = {offsetof(struct queueInfoEnt, rLimits[LSF_RLIMIT_FSIZE]), XDR_O_INT},
    [QUEUE_OUTPUT_MAX_MEMLIMIT] = {offsetof(struct queueInfoEnt, rLimits[LSF_RLIMIT_RSS]), XDR_O_INT},
    [QUEUE_OUTPUT_DEFAULT_MEMLIMIT] = {offsetof(struct queueInfoEnt, defLimits[LSF_RLIMIT_RSS]), XDR_O_INT},
    [QUEUE_OUTPUT_MAX_PROCESSLIMIT] = {offsetof(struct queueInfoEnt, rLimits[LSF_RLIMIT_PROCESS]), XDR_O_INT},
    [QUEUE_OUTPUT_DEFAULT_PROCESSLIMIT] = {offsetof(struct queueInfoEnt, defLimits[LSF_RLIMIT_PROCESS]), XDR_O_INT},
    [QUEUE_OUTPUT_MAX_STACKLIMIT] = {offsetof(struct queueInfoEnt, rLimits[LSF_RLIMIT_STACK]), XDR_O_INT},
    [QUEUE_OUTPUT_MAX_SWAPLIMIT] = {offsetof(struct queueInfoEnt, rLimits[LSF_RLIMIT_SWAP]), XDR_O_INT},
    [QUEUE_OUTPUT_MAX_TASKLIMIT] = {offsetof(struct queueInfoEnt, procLimit), XDR_O_INT},
    [QUEUE_OUTPUT_MIN_TASKLIMIT] = {offsetof(struct queueInfoEnt, minProcLimit), XDR_O_INT},
    [QUEUE_OUTPUT_DEFAULT_TASKLIMIT] = {offsetof(struct queueInfoEnt, defProcLimit), XDR_O_INT},
};

bool_t
xdr_o_queueOutputReply(XDR *xdrs, struct queueInfoReply *reply, struct LSFHeader *hdr)
{
    int i;
    size_t budget = XDR_QUERY_MEMORY_LIMIT;
    (void)hdr;
    if (xdrs->x_op == XDR_FREE) {
        if (reply->queues)
            for (i = 0; i < reply->numQueues; i++)
                xdr_o_members(xdrs, &reply->queues[i], &reply->schema, xdr_o_queueFields);
        FREEUP(reply->queues);
        reply->numQueues = 0;
        return TRUE;
    }
    if (!xdr_o_schema(xdrs, &reply->schema, QUEUE_WIRE_COUNT) ||
        !xdr_int(xdrs, &reply->numQueues) ||
        !xdr_int(xdrs, &reply->badQueue) ||
        reply->numQueues < 0 ||
        !xdr_has_elements(xdrs, reply->numQueues, (size_t)reply->schema.count * 4) ||
        !xdr_budget_take(&budget, reply->numQueues, sizeof(struct queueInfoEnt)))
        return FALSE;
    if (xdrs->x_op == XDR_DECODE && reply->numQueues) {
        reply->queues = calloc(reply->numQueues, sizeof(struct queueInfoEnt));
        if (!reply->queues) return FALSE;
    }
    for (i = 0; i < reply->numQueues; i++) {
        struct queueInfoEnt *row = &reply->queues[i];
        if (!xdr_o_members(xdrs, row, &reply->schema, xdr_o_queueFields))
            return FALSE;
    }
    return TRUE;
}
