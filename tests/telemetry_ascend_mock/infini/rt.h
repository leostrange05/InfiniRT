#pragma once
#include <infini/rt/telemetry.h>
namespace infini::rt::runtime {
using Error = int;
inline constexpr Error kSuccess = 0;
Error GetDeviceCount(Device::Type, int*);
}
