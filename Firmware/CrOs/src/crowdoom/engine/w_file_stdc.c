// CroS V5.9.26: GPL engine port, controlled PSRAM allocations and file access.
#pragma GCC optimize("O2")
#include "../crowdoom_alloc.h"
// CroS adaptation of the GPLv2+ DoomGeneric WAD backend.
// Copyright(C) 1993-1996 Id Software, Inc.
// Copyright(C) 2005-2014 Simon Howard
#include "m_misc.h"
#include "w_file.h"
#include "z_zone.h"
extern wad_file_class_t stdc_wad_file;
static wad_file_t *W_StdC_OpenFile(char *path){
    size_t length=0;
    if(!crowdoom_wad_bytes(path,&length)||length>UINT32_MAX)return NULL;
    wad_file_t *result=Z_Malloc(sizeof(*result),PU_STATIC,0);
    result->file_class=&stdc_wad_file;
    // Keep the original zone cache semantics, but serve every read from PSRAM.
    result->mapped=NULL;
    result->length=(unsigned int)length;
    return result;
}
static void W_StdC_CloseFile(wad_file_t *wad){Z_Free(wad);}
size_t W_StdC_Read(wad_file_t *wad,unsigned int offset,void *buffer,size_t count){
    size_t n=0; const uint8_t *data=crowdoom_wad_bytes(NULL,&n);
    if(!data||offset>n||count>n-offset)return 0;
    memcpy(buffer,data+offset,count);
    return count;
}
wad_file_class_t stdc_wad_file={W_StdC_OpenFile,W_StdC_CloseFile,W_StdC_Read};
