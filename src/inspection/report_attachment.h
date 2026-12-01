#ifndef THERMAL_REPORT_ATTACHMENT_H
#define THERMAL_REPORT_ATTACHMENT_H
#include "assembly/assembly.h"
typedef struct ReceiverReportAttachment {
 cJSON *document;uint64_t revision;unsigned sample,cell;int focus;char message[160];
} ReceiverReportAttachment;
uint64_t receiver_report_revision(const AssemblySession *);
int receiver_report_open(AssemblySession *,const char *,const char *);
int receiver_report_example(AssemblySession *,unsigned);
cJSON *receiver_report_inspect(const AssemblySession *);
cJSON *receiver_report_dispatch(AssemblySession *,const cJSON *);
void receiver_report_close(AssemblySession *);
#endif
