#pragma once
#include <cstdint>
#include <cstddef>
// Host stand-in. ConfigStore::eraseEverything() walks the NVS partition for the
// factory reset; nothing on the glass reaches it, so the walk finds nothing.
typedef int esp_err_t;
typedef uint32_t nvs_handle_t;
typedef struct nvs_opaque_iterator_t* nvs_iterator_t;
typedef enum { NVS_READONLY, NVS_READWRITE } nvs_open_mode_t;
typedef enum { NVS_TYPE_ANY = 0xff } nvs_type_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define NVS_KEY_NAME_MAX_SIZE 16
#define NVS_DEFAULT_PART_NAME "nvs"
typedef struct {
  char namespace_name[NVS_KEY_NAME_MAX_SIZE];
  char key[NVS_KEY_NAME_MAX_SIZE];
  nvs_type_t type;
} nvs_entry_info_t;
inline esp_err_t nvs_entry_find(const char*, const char*, nvs_type_t, nvs_iterator_t* it) {
  *it = nullptr;
  return ESP_FAIL;
}
inline esp_err_t nvs_entry_next(nvs_iterator_t*) { return ESP_FAIL; }
inline esp_err_t nvs_entry_info(nvs_iterator_t, nvs_entry_info_t*) { return ESP_FAIL; }
inline void nvs_release_iterator(nvs_iterator_t) {}
inline esp_err_t nvs_open(const char*, nvs_open_mode_t, nvs_handle_t*) { return ESP_FAIL; }
inline esp_err_t nvs_erase_all(nvs_handle_t) { return ESP_FAIL; }
inline esp_err_t nvs_commit(nvs_handle_t) { return ESP_FAIL; }
inline void nvs_close(nvs_handle_t) {}
