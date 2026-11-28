#pragma once
#include <cstdint>
using aclError = int;
#define ACL_SUCCESS 0
aclError aclrtGetLogicDevIdByUserDevId(std::int32_t, std::int32_t*);
