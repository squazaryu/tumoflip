#pragma once
#include "power.h"

/* Private coherent copy of the service's published readings; no queue or HAL I/O. */
void power_get_info_cached(Power* power, PowerInfo* info);
