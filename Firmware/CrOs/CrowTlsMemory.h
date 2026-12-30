#pragma once
// Arduino ESP32 3.3 / IDF 5.5: install a single Mbed TLS allocator at startup.
// Only the CroS suite worker may direct TLS allocations into ordinary PSRAM.
// Other tasks keep the core's CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC behavior.
#include <atomic>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#if defined(CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC) && CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC
#include <mbedtls/platform.h>
#if defined(MBEDTLS_PLATFORM_MEMORY) && !defined(MBEDTLS_PLATFORM_CALLOC_MACRO) && !defined(MBEDTLS_PLATFORM_FREE_MACRO)
#define CROS_TLS_RUNTIME_ALLOCATOR 1
#if __has_include(<esp_flash_encrypt.h>)
#include <esp_flash_encrypt.h>
#define CROS_TLS_FLASH_ENC_QUERY 1
#endif
#endif
#endif

namespace crowTlsMemory {
static constexpr unsigned TLS_INTERNAL_CAPS=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
static constexpr unsigned TLS_PSRAM_CAPS=MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT;
static bool installed=false,keepRecordsInternal=true;
#if defined(CROS_TLS_RUNTIME_ALLOCATOR)
static std::atomic<TaskHandle_t> worker{nullptr};
struct Stats{size_t externalCalls,externalBytes,internalCalls,internalBytes,failedCalls,lastFailedBytes;};
static Stats stats{};
#if defined(CONFIG_MBEDTLS_ASYMMETRIC_CONTENT_LEN) && CONFIG_MBEDTLS_ASYMMETRIC_CONTENT_LEN
static constexpr size_t RECORD_MIN=CONFIG_MBEDTLS_SSL_IN_CONTENT_LEN<CONFIG_MBEDTLS_SSL_OUT_CONTENT_LEN?
  CONFIG_MBEDTLS_SSL_IN_CONTENT_LEN:CONFIG_MBEDTLS_SSL_OUT_CONTENT_LEN;
#elif defined(CONFIG_MBEDTLS_SSL_MAX_CONTENT_LEN)
static constexpr size_t RECORD_MIN=CONFIG_MBEDTLS_SSL_MAX_CONTENT_LEN;
#else
static constexpr size_t RECORD_MIN=16384;
#endif
static void *allocate(size_t n,size_t size){
  if(size&&n>SIZE_MAX/size)return nullptr;
  const size_t requested=n*size;
  const auto task=worker.load(std::memory_order_acquire);
  const bool scoped=task&&task==xTaskGetCurrentTaskHandle();
  if(!scoped)return heap_caps_calloc(n,size,TLS_INTERNAL_CAPS);
  // Keep large record-sized buffers internal if hardware memory protection
  // is enabled, to avoid potential AES-DMA external alignment constraints.
  const bool external=!(keepRecordsInternal&&requested>=RECORD_MIN);
  void *p=heap_caps_calloc(n,size,external?TLS_PSRAM_CAPS:TLS_INTERNAL_CAPS);
  if(p){
    if(external){++stats.externalCalls;stats.externalBytes+=requested;}
    else{++stats.internalCalls;stats.internalBytes+=requested;}
  }else{++stats.failedCalls;stats.lastFailedBytes=requested;}
  return p;
}
// Both allocators use the same capability heap. The free hook is valid for
// allocations made before installation and for any task.
static void release(void*p){heap_caps_free(p);}
#endif
static void init(){
#if defined(CROS_TLS_RUNTIME_ALLOCATOR)
  if(installed)return;
  // Do not override the SDK's encryption or ECC settings. If the runtime
  // encryption query is unavailable, conservatively retain large buffers.
#if defined(CONFIG_SPIRAM_ECC_ENABLE) && CONFIG_SPIRAM_ECC_ENABLE
  keepRecordsInternal=true;
#elif defined(CROS_TLS_FLASH_ENC_QUERY)
  keepRecordsInternal=esp_flash_encryption_enabled();
#else
  keepRecordsInternal=true;
#endif
  installed=mbedtls_platform_set_calloc_free(allocate,release)==0;
  Serial.printf("[CroS Net] TLS allocator: %s; record buffers=%s\n",
    installed?"worker PSRAM":"SDK default",installed&&!keepRecordsInternal?"PSRAM":"internal");
#else
  Serial.println("[CroS Net] TLS allocator: SDK default (runtime override unavailable or not needed)");
#endif
}
static bool active(){
#if defined(CROS_TLS_RUNTIME_ALLOCATOR)
  return installed&&worker.load(std::memory_order_acquire)!=nullptr;
#else
  return false;
#endif
}
static bool allExternal(){return active()&&!keepRecordsInternal;}
static void beginJob(){
#if defined(CROS_TLS_RUNTIME_ALLOCATOR)
  if(installed){stats={};worker.store(xTaskGetCurrentTaskHandle(),std::memory_order_release);}
#endif
}
static void endJob(){
#if defined(CROS_TLS_RUNTIME_ALLOCATOR)
  if(!active())return;
  worker.store(nullptr,std::memory_order_release);
  Serial.printf("[CroS Net] TLS allocations: PSRAM=%lu bytes/%lu calls; internal=%lu bytes/%lu calls; failed=%lu last=%lu bytes\n",
    (unsigned long)stats.externalBytes,(unsigned long)stats.externalCalls,
    (unsigned long)stats.internalBytes,(unsigned long)stats.internalCalls,
    (unsigned long)stats.failedCalls,(unsigned long)stats.lastFailedBytes);
#endif
}
} // namespace crowTlsMemory
