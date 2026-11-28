#pragma once
// Test declarations only. Real builds use installed vendor SDK headers.
int dcmi_init();
int dcmi_get_card_id_device_id_from_logicid(int*, int*, unsigned int);
int dcmi_get_device_logic_id(int*, int, int);
int dcmi_get_device_temperature(int, int, int*);
int dcmi_get_device_power_info(int, int, int*);
