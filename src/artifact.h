#ifndef TILLER_ARTIFACT_H
#define TILLER_ARTIFACT_H

#include "run.h"
#include "sha3.h"

typedef struct {
  char program[DIGEST_SIZE], weights[DIGEST_SIZE], base[DIGEST_SIZE];
} EntryIdentity;

int identify_entry(Kernel *k, int count, char **names, EntryIdentity *id);
int publish_checked(const char *path, unsigned char *data, size_t length, Diagnostic *error);

typedef enum { OVERLAY, BUNDLE, CONTROL_VECTOR, LORA_ADAPTER } ArtifactMode;

/* Compilation borrows a completely checked program and its model.
 * Execution owns a fresh kernel. Both return a process exit status. */
int compile_artifact(const Kernel *k, Program *p, ArtifactMode mode, const char *path,
                     const char *target, int count, char **names);
int execute_artifact(const char *path, const char *base, Diagnostic *error);

#endif
