/* Synthetic accounting in a dedicated operator-owned database. An order
 * reserves a pair of hashes. A successful receipt and its simulated debit
 * are one transaction, committed before a single response byte is sent. */
#define _XOPEN_SOURCE 700
#include "http.h"
#include <sqlite3.h>
#include <stdlib.h>
#include <string.h>

#define APP 0x544d3133
#define CACHE_CAP 8192

static int sql(sqlite3 *db, const char *s) {
  return sqlite3_exec(db,s,NULL,NULL,NULL)==SQLITE_OK;
}

static int number(sqlite3 *db, const char *s) {
  sqlite3_stmt *q=NULL;
  int n=-1;
  if (sqlite3_prepare_v2(db,s,-1,&q,NULL)==SQLITE_OK && sqlite3_step(q)==SQLITE_ROW)
    n=sqlite3_column_int(q,0);
  return sqlite3_finalize(q)==SQLITE_OK ? n : -1;
}

/* Canonicalize only the parent directory so platform directory symlinks such
 * as /tmp -> /private/tmp work while SQLITE_OPEN_NOFOLLOW still rejects a
 * symlinked ledger file itself. */
static char *canonical_ledger(const char *path) {
  const char *slash=strrchr(path,'/'), *base=slash ? slash+1 : path;
  char *dir=NULL, *resolved=NULL, *full=NULL;
  size_t dlen, rlen, blen;
  if (!*path || !strcmp(path,":memory:") || !*base ||
      !strcmp(base,".") || !strcmp(base,"..")) return NULL;
  if (!slash) {
    resolved=realpath(".",NULL);
  } else {
    dlen=slash==path ? 1 : (size_t)(slash-path);
    dir=malloc(dlen+1);
    if (!dir) return NULL;
    memcpy(dir,path,dlen);
    dir[dlen]=0;
    resolved=realpath(dir,NULL);
    free(dir);
  }
  if (!resolved) return NULL;
  rlen=strlen(resolved);
  blen=strlen(base);
  full=malloc(rlen+blen+2);
  if (full) {
    memcpy(full,resolved,rlen);
    if (rlen==1 && resolved[0]=='/') {
      memcpy(full+1,base,blen+1);
    } else {
      full[rlen]='/';
      memcpy(full+rlen+1,base,blen+1);
    }
  }
  free(resolved);
  return full;
}

static int open_ledger(sqlite3 **db, const char *path, int view) {
  int id, rc, mode=view ? SQLITE_OPEN_READONLY : SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE;
  char *full=canonical_ledger(path);
  if (!full) return 0;
  rc=sqlite3_open_v2(full,db,mode|SQLITE_OPEN_NOFOLLOW,NULL);
  free(full);
  if (rc!=SQLITE_OK || sqlite3_busy_timeout(*db,65000)!=SQLITE_OK ||
      !sql(*db,"PRAGMA trusted_schema=OFF")) return 0;
  if (!view && !sql(*db,"PRAGMA synchronous=FULL; BEGIN IMMEDIATE")) return 0;
  id=number(*db,"PRAGMA application_id");
  if (id==0 && !view && number(*db,"PRAGMA user_version")==0 &&
      number(*db,"SELECT count(*) FROM sqlite_schema")==0) {
    if (!sql(*db,
      "PRAGMA application_id=0x544d3133; PRAGMA user_version=1;"
      "CREATE TABLE orders(id TEXT PRIMARY KEY,ticket TEXT UNIQUE NOT NULL,"
      "request TEXT NOT NULL,receipt TEXT) STRICT;"
      "CREATE TABLE traffic(op INTEGER PRIMARY KEY,attempts INTEGER,quotes INTEGER,"
      "retries INTEGER,completions INTEGER,replays INTEGER,failures INTEGER,"
      "payment_failures INTEGER,conflicts INTEGER,settlements INTEGER,units INTEGER) STRICT;"
      "INSERT INTO traffic VALUES(0,0,0,0,0,0,0,0,0,0,0),"
      "(1,0,0,0,0,0,0,0,0,0,0),(2,0,0,0,0,0,0,0,0,0,0)")) return 0;
    id=number(*db,"PRAGMA application_id");
  }
  return id==APP && number(*db,"PRAGMA user_version")==1;
}

/* Only literal assignments and the internal endpoint enum enter this SQL. */
static int count(sqlite3 *db, Endpoint op, const char *assignments) {
  char update[256];
  int n=snprintf(update,sizeof update,"UPDATE traffic SET %s WHERE op=%d",assignments,(int)op);
  return n>0 && (size_t)n<sizeof update && sql(db,update) && sqlite3_changes(db)==1;
}

static int order_step(sqlite3_stmt *q, const Request *req) {
  if (sqlite3_bind_text(q,1,req->id,-1,SQLITE_STATIC)!=SQLITE_OK ||
      sqlite3_bind_text(q,2,req->ticket,-1,SQLITE_STATIC)!=SQLITE_OK ||
      sqlite3_bind_text(q,3,req->request,-1,SQLITE_STATIC)!=SQLITE_OK)
    return SQLITE_ERROR;
  return sqlite3_step(q);
}

static int attempt(sqlite3 *db, const Request *req, Reply *reply) {
  sqlite3_stmt *q=NULL;
  int same, rc, orders;
  if (!count(db,req->op,"attempts=attempts+1")) return 0;
  if (reply->status) return 1;
  if (sqlite3_prepare_v2(db,
        "SELECT id=?1 AND ticket=?2 AND request=?3 FROM orders WHERE id=?1 OR ticket=?2",
        -1,&q,NULL)!=SQLITE_OK) return 0;
  rc=order_step(q,req);
  same=rc==SQLITE_ROW && sqlite3_column_int(q,0);
  if (sqlite3_finalize(q)!=SQLITE_OK) return 0;
  if (rc==SQLITE_ROW) {
    if (same) return count(db,req->op,"retries=retries+1");
    reply->code="ORDER_CONFLICT";
    reply->status=409;
    return 1;
  }
  if (rc!=SQLITE_DONE) return 0;
  orders=number(db,"SELECT count(*) FROM orders");
  if (orders<0) return 0;
  if (orders>=1024) {
    reply->code="MOCK_CAPACITY";
    reply->status=503;
    return 1;
  }
  if (sqlite3_prepare_v2(db,"INSERT INTO orders VALUES(?1,?2,?3,NULL)",-1,&q,NULL)!=SQLITE_OK)
    return 0;
  rc=order_step(q,req);
  return sqlite3_finalize(q)==SQLITE_OK && rc==SQLITE_DONE;
}

/* The second transaction re-reads the record under the writer lock. A
 * second client can have completed it between reservation and this read. */
static int lookup(sqlite3 *db, const Request *req, Reply *reply) {
  static char cached[CACHE_CAP];
  sqlite3_stmt *q=NULL;
  int ok=0;
  if (sqlite3_prepare_v2(db,
      "SELECT receipt FROM orders WHERE id=?1 AND ticket=?2 AND request=?3",
      -1,&q,NULL)!=SQLITE_OK) return 0;
  if (order_step(q,req)==SQLITE_ROW) {
    if (sqlite3_column_type(q,0)==SQLITE_NULL) ok=1;
    else {
      const unsigned char *s=sqlite3_column_text(q,0);
      int n=sqlite3_column_bytes(q,0);
      if (s && n>0 && n<CACHE_CAP && s[n-1]=='\n' && !memchr(s,0,(size_t)n)) {
        memcpy(cached,s,(size_t)n);
        cached[n]=0;
        reply->receipt=cached;
        ok=1;
      }
    }
  }
  return sqlite3_finalize(q)==SQLITE_OK && ok;
}

static int complete(sqlite3 *db, const Request *req, Reply *reply) {
  sqlite3_stmt *q=NULL;
  int rc;
  char update[128];
  if (strlen(reply->receipt)>=CACHE_CAP || sqlite3_prepare_v2(db,
      "UPDATE orders SET receipt=?2 WHERE id=?1 AND receipt IS NULL",
      -1,&q,NULL)!=SQLITE_OK) return 0;
  rc=SQLITE_ERROR;
  if (sqlite3_bind_text(q,1,req->id,-1,SQLITE_STATIC)==SQLITE_OK &&
      sqlite3_bind_text(q,2,reply->receipt,-1,SQLITE_STATIC)==SQLITE_OK)
    rc=sqlite3_step(q);
  if (sqlite3_finalize(q)!=SQLITE_OK || rc!=SQLITE_DONE || sqlite3_changes(db)!=1)
    return 0;
  snprintf(update,sizeof update,
    "completions=completions+1,settlements=settlements+1,units=units+%d",price(req->op));
  return count(db,req->op,update);
}

static int record_outcome(sqlite3 *db, const Request *req, const Reply *reply) {
  if (reply->status==402) {
    if (!req->payment) return count(db,req->op,"quotes=quotes+1");
    return count(db,req->op,"failures=failures+1,payment_failures=payment_failures+1");
  }
  if (reply->status==409) return count(db,req->op,"failures=failures+1,conflicts=conflicts+1");
  return count(db,req->op,"failures=failures+1");
}

static int finalize_order(sqlite3 *db, const Request *req, Reply *reply, Policy policy,
                          int status, char *compiled) {
  if (!lookup(db,req,reply)) return 0;
  if (reply->receipt) {
    reply->status=200;
    return count(db,req->op,"replays=replays+1");
  }
  reply->status=status;
  reply->receipt=compiled;
  if (reply->status==200) {
    if (policy!=FAIL_SETTLEMENT) return complete(db,req,reply);
    reply->status=402;
    reply->receipt=NULL;
    reply->code="SETTLEMENT_FAILED";
    settled(req,reply,0);
  }
  return record_outcome(db,req,reply);
}

int exchange(const char *path, const Request *req, Reply *reply, Policy policy) {
  sqlite3 *db=NULL;
  int ok=open_ledger(&db,path,0) && attempt(db,req,reply), run=0;
  if (ok) {
    if (reply->status) ok=record_outcome(db,req,reply);
    else {
      ok=lookup(db,req,reply);
      if (ok && reply->receipt) {
        reply->status=200;
        ok=count(db,req->op,"replays=replays+1");
      } else if (ok && policy==DECLINE) {
        reply->code="MOCK_DECLINED";
        reply->status=402;
        ok=record_outcome(db,req,reply);
      } else if (ok) run=1;
    }
    /* Preserve an interrupted attempt and release the writer lock before running langc. */
    if (ok) ok=sql(db,"COMMIT");
  }
  if (ok && run) {
    int status=compile_request(req,reply);
    char *compiled=reply->receipt;
    reply->receipt=NULL;
    ok=sql(db,"BEGIN IMMEDIATE") &&
       finalize_order(db,req,reply,policy,status,compiled) &&
       sql(db,"COMMIT");
  }
  if (sqlite3_close(db)!=SQLITE_OK || !ok) {
    *reply=(Reply){503,"MOCK_LEDGER"};
    return 0;
  }
  if (reply->status==200) settled(req,reply,1);
  return 1;
}

int report_traffic(const char *path) {
  static const char *const names[]={"unknown","check","verify"};
  enum { COUNTERS = 11 };
  sqlite3_int64 counters[3][COUNTERS];
  sqlite3 *db=NULL;
  sqlite3_stmt *q=NULL;
  int i=0, col, rc=SQLITE_ERROR;
  int ok=open_ledger(&db,path,1) && sqlite3_prepare_v2(db,
      "SELECT op,attempts,quotes,retries,completions,replays,failures,"
      "payment_failures,conflicts,settlements,units,"
      "attempts-quotes-completions-replays-failures AS unfinished FROM traffic ORDER BY op",
      -1,&q,NULL)==SQLITE_OK;
  if (ok) {
    while ((rc=sqlite3_step(q))==SQLITE_ROW && i<3 && sqlite3_column_int(q,0)==i) {
      for (col=1;col<=COUNTERS;col++) {
        if (sqlite3_column_type(q,col)!=SQLITE_INTEGER) ok=0;
        counters[i][col-1]=sqlite3_column_int64(q,col);
        if (counters[i][col-1]<0) ok=0;
      }
      i++;
    }
  }
  if (ok && i==3 && rc==SQLITE_DONE) {
    printf("{\"schema\":\"tiller-usage-v1\",\"mode\":\"test\",\"synthetic\":{");
    for (i=0;i<3;i++) {
      printf("%s\"%s\":{",i?",":"",names[i]);
      for (col=1;col<=COUNTERS;col++)
        printf("%s\"%s\":%lld",col>1?",":"",sqlite3_column_name(q,col),
               (long long)counters[i][col-1]);
      putchar('}');
    }
    puts("},\"actual\":{\"enabled\":false,\"payments\":0,\"settled\":0}}");
  }
  if (sqlite3_finalize(q)!=SQLITE_OK) ok=0;
  if (sqlite3_close(db)!=SQLITE_OK) ok=0;
  return ok && i==3 && rc==SQLITE_DONE && !fflush(stdout) && !ferror(stdout);
}
