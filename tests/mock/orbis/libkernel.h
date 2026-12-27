#pragma once
#include <sys/stat.h>
#include <stdint.h>
using OrbisKernelStat=struct stat;
int32_t sceKernelFstat(int,OrbisKernelStat*);
int32_t sceKernelFchmod(int,mode_t);
int32_t sceKernelUsleep(uint32_t);
using OrbisKernelModule=int32_t;
int32_t sceKernelGetModuleList(OrbisKernelModule*,size_t,size_t*);
