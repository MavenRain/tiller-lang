/* The CLI gate checks this whole receipt, including TIR1, model,
 * claim and table digests. Use its statement with test-only coins. */
static Hash fixture_statement(const char *path) {
  Hash h;
  char buf[2048], *start;
  const char *field = "\"statement\":\"";
  unsigned i;
  FILE *f = fopen(path,"rb");
  need(f && fgets(buf,sizeof(buf),f) && !fclose(f),"read pinned receipt");
  start = strstr(buf,field);
  need(start != NULL,"find statement");
  start += strlen(field);
  need(strspn(start,"0123456789abcdef") == 2*HASH_SIZE &&
       start[2*HASH_SIZE] == '"',"statement encoding");
  for (i = 0; i < HASH_SIZE; i++) {
    unsigned b;
    need(sscanf(start+2*i,"%2x",&b) == 1,"statement byte");
    h.b[i] = (unsigned char)b;
  }
  return h;
}
