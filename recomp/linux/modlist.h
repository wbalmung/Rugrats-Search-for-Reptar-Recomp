/* The installed mods, for the Linux launcher's Mods page (modlist.c). */
#pragma once
#include <stddef.h>
#include <dirent.h>

typedef struct {
    const char *id, *name, *version, *author, *desc, *err;   /* err "" = the game loads it */
    int on, tex_bad;
    char what[260];   /* "3 textures, 1 file" */
} MlMod;

int ml_load(const char *game, const char *ini, const char *disc);   /* reads <game>/mods again: how many */
const MlMod *ml_get(int i);                                         /* in load order, enabled ones first */
void ml_conflicts(char *out, size_t n);
int ml_save(const int *order, const int *on, int n);
int ml_switch_on(const char *ini, const char *id, const char *off);
int ml_add(const char *game, const char *src, int replace, char *id, size_t idn, char *err, size_t n);
int ml_remove(int i);
int ml_textures(const char *game, const char *id);
int ml_copytree(const char *from, const char *to, char *err, size_t n);
int ml_rmtree(const char *p);
