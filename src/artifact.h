#ifndef TILLER_ARTIFACT_H
#define TILLER_ARTIFACT_H

#include "run.h"

typedef enum { OVERLAY, BUNDLE, CONTROL_VECTOR } ArtifactMode;

/* Compilation borrows a completely checked program and its model.
 * Execution owns a fresh kernel. Both return a process exit status. */
int compile_artifact(const Kernel *k, Program *p, ArtifactMode mode, const char *path,
                     int count, char **names);
int execute_artifact(const char *path, const char *base, Diagnostic *error);

#endif
