#pragma once
// Private wrappers for the GPL C engine only. Never include this in the INO.
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
void *crowdoom_malloc(size_t n);
void *crowdoom_calloc(size_t n,size_t size);
void *crowdoom_realloc(void *ptr,size_t size);
void crowdoom_free(void *ptr);
char *crowdoom_strdup(const char *str);
FILE *crowdoom_fopen(const char *path,const char *mode);
int crowdoom_fclose(FILE *f);
size_t crowdoom_fread(void *dst,size_t size,size_t count,FILE *f);
size_t crowdoom_fwrite(const void *src,size_t size,size_t count,FILE *f);
const uint8_t *crowdoom_wad_bytes(const char *path,size_t *size);
void crowdoom_fail(const char *detail) __attribute__((noreturn));
void crowdoom_exit(int code) __attribute__((noreturn));
#ifndef CROWDOOM_RUNTIME_IMPLEMENTATION
#define malloc crowdoom_malloc
#define calloc crowdoom_calloc
#define realloc crowdoom_realloc
#define free crowdoom_free
#define strdup crowdoom_strdup
#define fopen crowdoom_fopen
#define fclose crowdoom_fclose
#define fread crowdoom_fread
#define fwrite crowdoom_fwrite
#define exit crowdoom_exit
#endif
