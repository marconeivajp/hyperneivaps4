#pragma once
struct utsname { char sysname[65], nodename[65], release[65], version[65], machine[65]; };
static inline int uname(struct utsname* u) { __builtin_strcpy(u->sysname, "Windows"); __builtin_strcpy(u->nodename, "PC"); __builtin_strcpy(u->release, "10"); __builtin_strcpy(u->version, "10"); __builtin_strcpy(u->machine, "x86_64"); return 0; }
