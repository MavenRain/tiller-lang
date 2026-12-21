/* Offline, one-shot adapter. There is intentionally no listening mode. */
#include "http.h"
#include <signal.h>
#include <string.h>
#include <sys/stat.h>

int main(int argc, char **argv) {
  Request req={0};
  Reply reply={0};
  Policy policy;
  umask(077);
  if (argc!=3) return 2;
  if (!strcmp(argv[1],"--stats")) return report_traffic(argv[2]) ? 0 : 2;
  if (!strcmp(argv[1],"--mock")) policy=MOCK;
  else if (!strcmp(argv[1],"--mock-decline")) policy=DECLINE;
  else if (!strcmp(argv[1],"--mock-fail")) policy=FAIL_SETTLEMENT;
  else return 2;
  signal(SIGPIPE,SIG_IGN);
  reply.code="INVALID_REQUEST";
  reply.status=read_http(&req,&reply);
  if (!reply.status) reply.status=payment(&req,&reply);
  exchange(argv[2],&req,&reply,policy);
  return write_http(&reply) ? 0 : 2;
}
