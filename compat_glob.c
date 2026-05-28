#include "config.h"

#ifdef _WIN32

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compat_glob.h"

static char *
get_directory(const char *pattern)
{
  const char *last_sep = NULL;
  const char *p;

  for (p = pattern; *p; p++) {
    if (*p == '/' || *p == '\\')
      last_sep = p;
  }

  if (!last_sep)
    return strdup("");

  size_t len = last_sep - pattern + 1;
  char *dir = malloc(len + 1);
  if (!dir) return NULL;
  memcpy(dir, pattern, len);
  dir[len] = '\0';
  return dir;
}

static int
has_magic(const char *pattern)
{
  const char *p;
  for (p = pattern; *p; p++) {
    if (*p == '*' || *p == '?' || *p == '[')
      return 1;
  }
  return 0;
}

int
glob(const char *pattern, int flags, int (*errfunc)(const char *, int), glob_t *pglob)
{
  WIN32_FIND_DATAA fdata;
  HANDLE hFind;
  char *dir;
  size_t count = 0;
  size_t capacity = 16;
  char **paths = NULL;

  (void)errfunc;

  if (!(flags & GLOB_APPEND)) {
    pglob->gl_pathc = 0;
    pglob->gl_pathv = NULL;
    pglob->gl_offs = 0;
  }

  if ((flags & GLOB_NOMAGIC) && !has_magic(pattern)) {
    DWORD attrs = GetFileAttributesA(pattern);
    if (attrs == INVALID_FILE_ATTRIBUTES)
      return GLOB_NOMATCH;

    char **new_pathv;
    size_t old_count = pglob->gl_pathc;
    new_pathv = realloc(pglob->gl_pathv, (old_count + 2) * sizeof(char *));
    if (!new_pathv)
      return GLOB_NOSPACE;
    pglob->gl_pathv = new_pathv;
    pglob->gl_pathv[old_count] = strdup(pattern);
    if (!pglob->gl_pathv[old_count])
      return GLOB_NOSPACE;
    pglob->gl_pathc = old_count + 1;
    pglob->gl_pathv[pglob->gl_pathc] = NULL;
    return 0;
  }

  dir = get_directory(pattern);
  if (!dir)
    return GLOB_NOSPACE;

  hFind = FindFirstFileA(pattern, &fdata);
  if (hFind == INVALID_HANDLE_VALUE) {
    free(dir);
    return GLOB_NOMATCH;
  }

  paths = malloc(capacity * sizeof(char *));
  if (!paths) {
    FindClose(hFind);
    free(dir);
    return GLOB_NOSPACE;
  }

  do {
    if (strcmp(fdata.cFileName, ".") == 0 || strcmp(fdata.cFileName, "..") == 0)
      continue;

    if (count >= capacity) {
      capacity *= 2;
      char **new_paths = realloc(paths, capacity * sizeof(char *));
      if (!new_paths) {
        for (size_t i = 0; i < count; i++) free(paths[i]);
        free(paths);
        FindClose(hFind);
        free(dir);
        return GLOB_NOSPACE;
      }
      paths = new_paths;
    }

    size_t dir_len = strlen(dir);
    size_t name_len = strlen(fdata.cFileName);
    paths[count] = malloc(dir_len + name_len + 1);
    if (!paths[count]) {
      for (size_t i = 0; i < count; i++) free(paths[i]);
      free(paths);
      FindClose(hFind);
      free(dir);
      return GLOB_NOSPACE;
    }
    memcpy(paths[count], dir, dir_len);
    memcpy(paths[count] + dir_len, fdata.cFileName, name_len + 1);
    count++;
  } while (FindNextFileA(hFind, &fdata));

  FindClose(hFind);
  free(dir);

  if (count == 0) {
    free(paths);
    return GLOB_NOMATCH;
  }

  /* Merge with existing results if GLOB_APPEND */
  size_t old_count = pglob->gl_pathc;
  size_t total = old_count + count;
  char **new_pathv = realloc(pglob->gl_pathv, (total + 1) * sizeof(char *));
  if (!new_pathv) {
    for (size_t i = 0; i < count; i++) free(paths[i]);
    free(paths);
    return GLOB_NOSPACE;
  }
  pglob->gl_pathv = new_pathv;
  for (size_t i = 0; i < count; i++) {
    pglob->gl_pathv[old_count + i] = paths[i];
  }
  pglob->gl_pathc = total;
  pglob->gl_pathv[total] = NULL;

  free(paths);
  return 0;
}

void
globfree(glob_t *pglob)
{
  if (pglob->gl_pathv) {
    for (size_t i = 0; i < pglob->gl_pathc; i++) {
      free(pglob->gl_pathv[i]);
    }
    free(pglob->gl_pathv);
    pglob->gl_pathv = NULL;
  }
  pglob->gl_pathc = 0;
}

#endif /* _WIN32 */
