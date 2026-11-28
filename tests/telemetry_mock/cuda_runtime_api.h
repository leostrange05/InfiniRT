#pragma once
using cudaError_t = int;
constexpr int cudaSuccess = 0;
struct cudaUUID_t { char bytes[16]; };
struct cudaDeviceProp { cudaUUID_t uuid; };
cudaError_t cudaGetDeviceCount(int*);
cudaError_t cudaGetDeviceProperties(cudaDeviceProp*, int);
cudaError_t cudaDeviceGetPCIBusId(char*, int, int);
enum cudaMemcpyKind { cudaMemcpyHostToDevice, cudaMemcpyDeviceToHost };
cudaError_t cudaSetDevice(int);
cudaError_t cudaMemcpy(void*, const void*, unsigned long long, cudaMemcpyKind);
cudaError_t cudaMallocHost(void**, unsigned long long);
cudaError_t cudaMalloc(void**, unsigned long long);
cudaError_t cudaFree(void*);
cudaError_t cudaFreeHost(void*);
cudaError_t cudaRuntimeGetVersion(int*);
cudaError_t cudaDriverGetVersion(int*);
