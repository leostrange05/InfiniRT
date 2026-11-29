#pragma once
struct mcDeviceProp_t { struct { char bytes[16]; } uuid; };
using mcError_t = int;
constexpr mcError_t mcSuccess = 0;
mcError_t mcGetDeviceCount(int*);
mcError_t mcGetDeviceProperties(mcDeviceProp_t*, int);
