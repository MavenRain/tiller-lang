/* Optional measurement tool. Run from the project root with the pinned
 * tiktoken available to the embedded Python. Never part of make check. */
#define _POSIX_C_SOURCE 200809L
#define PY_SSIZE_T_CLEAN
#define Py_LIMITED_API 0x030b0000
#include <Python.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int count(PyObject *enc, const char *path) {
  static char source[65536];
  static const char marker[] = "# [allow-script] Requested NumPy comparison library.\n";
  FILE *f = fopen(path, "rb");
  PyObject *text, *ids, *again;
  size_t n, skip;
  Py_ssize_t tokens;
  int ok;
  if (!f) return 0;
  n = fread(source, 1, sizeof(source), f);
  ok = !ferror(f) && feof(f);
  if (fclose(f) || !ok || !n || source[n-1] != '\n') return 0;
  skip = n >= sizeof(marker)-1 && !memcmp(source, marker, sizeof(marker)-1)
    ? sizeof(marker)-1 : 0;
  text = PyUnicode_DecodeUTF8(source + skip, (Py_ssize_t)(n - skip), "strict");
  if (!text) return 0;
  ids = PyObject_CallMethod(enc, "encode_ordinary", "O", text);
  again = ids ? PyObject_CallMethod(enc, "decode", "O", ids) : NULL;
  tokens = again ? PyObject_Length(ids) : -1;
  ok = tokens > 0 && again && PyObject_RichCompareBool(text, again, Py_EQ) == 1;
  Py_XDECREF(again);
  Py_XDECREF(ids);
  Py_DECREF(text);
  if (ok && printf("%s\t%lu\t%lu\t%ld\n", path, (unsigned long)n,
                   (unsigned long)(n - skip), (long)tokens) < 0) ok = 0;
  return ok;
}

int main(int argc, char **argv) {
  PyObject *module, *version, *pin, *enc;
  int ok, i;
  if (argc < 3) {
    fputs("usage: count CACHE SOURCE ...\n", stderr);
    return 2;
  }
  if (setenv("TIKTOKEN_CACHE_DIR", argv[1], 1) ||
      setenv("PYTHONDONTWRITEBYTECODE", "1", 1)) return 1;
  Py_Initialize();
  module = PyImport_ImportModule("tiktoken");
  version = module ? PyObject_GetAttrString(module, "__version__") : NULL;
  pin = version ? PyUnicode_FromString("0.13.0") : NULL;
  ok = version && pin && PyObject_RichCompareBool(version, pin, Py_EQ) == 1;
  enc = ok ? PyObject_CallMethod(module, "get_encoding", "s", "o200k_base") : NULL;
  if (!enc) {
    fputs("requires tiktoken 0.13.0 and o200k_base\n", stderr);
    ok = 0;
  }
  if (ok && puts("path\tfile_bytes\tcounted_bytes\ttokens") == EOF) ok = 0;
  for (i = 2; ok && i < argc; i++) {
    ok = count(enc, argv[i]);
    if (!ok) fprintf(stderr, "cannot measure %s\n", argv[i]);
  }
  Py_XDECREF(enc);
  Py_XDECREF(pin);
  Py_XDECREF(version);
  Py_XDECREF(module);
  if (PyErr_Occurred()) PyErr_Print();
  if (Py_FinalizeEx() < 0) ok = 0;
  if (fflush(stdout) || ferror(stdout)) ok = 0;
  return ok ? 0 : 1;
}
