#pragma once
// Test declarations only. Real builds use installed vendor SDK headers.
int dcmi_init();
int dcmi_get_card_id_device_id_from_logicid(int*, int*, unsigned int);
int dcmi_get_device_logic_id(int*, int, int);
int dcmi_get_device_temperature(int, int, int*);
int dcmi_get_device_power_info(int, int, int*);
struct dcmi_hbm_info { unsigned long long memory_size; unsigned int freq; unsigned long long memory_usage; int temp; unsigned int bandwith_util_rate; };
struct dcmi_chip_info { unsigned char chip_type[32], chip_name[32], chip_ver[32]; unsigned int aicore_cnt; };
struct dcmi_pcie_info_all { unsigned int venderid, subvenderid, deviceid, subdeviceid; int domain; unsigned int bdf_busid, bdf_deviceid, bdf_funcid; unsigned char reserve[32]; };
int dcmi_get_device_hbm_info(int, int, dcmi_hbm_info*);
int dcmi_get_device_utilization_rate(int, int, int, unsigned int*);
enum dcmi_freq_type { TEST_FREQ_AICORE = 7 };
int dcmi_get_device_frequency(int, int, dcmi_freq_type, unsigned int*);
int dcmi_get_device_chip_info(int, int, dcmi_chip_info*);
int dcmi_get_device_pcie_info_v2(int, int, dcmi_pcie_info_all*);
