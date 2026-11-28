#pragma once
using cudaError_t = int;
constexpr int cudaSuccess = 0;
struct cudaUUID_t { char bytes[16]; };
struct cudaDeviceProp { cudaUUID_t uuid; };
cudaError_t cudaGetDeviceCount(int*);
cudaError_t cudaGetDeviceProperties(cudaDeviceProp*, int);
cudaError_t cudaDeviceGetPCIBusId(char*, int, int);
