#pragma once
struct musaUuid_t { char bytes[16]; };
using musaError_t = int;
constexpr musaError_t musaSuccess = 0;
musaError_t musaGetDeviceCount(int*);
musaError_t musaDeviceGetUuid(musaUuid_t*, int);
musaError_t musaDeviceGetPCIBusId(char*, int, int);
