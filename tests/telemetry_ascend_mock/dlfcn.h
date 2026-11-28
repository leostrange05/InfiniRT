#pragma once
#define RTLD_DEFAULT ((void*)0)
#define RTLD_NOW 1
#define RTLD_LOCAL 0
void* dlopen(const char*, int);
void* dlsym(void*, const char*);
