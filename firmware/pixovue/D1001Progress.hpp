#pragma once

#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
#include "D1001Timing.hpp"
#include "ResetDiagnostics.hpp"
#include <esp_freertos_hooks.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <new>

namespace pixovue::wdt {
using resetdiag::TaskId;
inline resetdiag::Diagnostics* diagnostics = nullptr;
inline Samples* samples = nullptr;
inline std::atomic<TaskHandle_t> writers[9]{};
inline std::atomic<uint32_t> idle[2]{};
inline std::atomic<uint32_t> httpPhase{0}, httpStatus{0}, httpClass{0}, cancellations{0};
inline std::atomic<uint32_t> lockOrderViolations{0};
struct Lock {
  std::atomic<unsigned> owner{255}, missed{0}, waited{UINT32_MAX}, held{UINT32_MAX};
  uint32_t start = 0;
};
inline Lock locks[3];
inline uint32_t now() { return uint32_t(esp_timer_get_time()); }
inline void finish(Metric m, uint32_t started) {
  if (samples) samples[m].push(now() - started, slowLimit(m));
}
struct Timer {
  Metric id;
  uint32_t start = now();
  ~Timer() { finish(id, start); }
};
inline void attach(TaskId id) {
  TaskHandle_t self = xTaskGetCurrentTaskHandle();
  writers[unsigned(id)].store(self);
  diagnostics->registerTask(id,self);
}
// Opaque handle comparison only. Never dereference a stored TCB.
inline TaskId caller() {
  auto self = xTaskGetCurrentTaskHandle();
  for (unsigned i=0; i<9; ++i)
    if (writers[i].load(std::memory_order_relaxed)==self) return TaskId(i);
  return TaskId::ws;
}
inline void stage(TaskId id, uint8_t value, uint8_t op = 0) {
  if (value==20) diagnostics->sampleTaskRuntime(id);
  diagnostics->taskProgress(id,value,op);
}
// esp_http_client_perform delivers these events synchronously in the caller.
// Record transitions only, never every chunk or header. Do not touch a WS slot
// when a transport is used outside the registered application tasks.
inline void httpProgress(uint8_t phase, uint8_t taskStage) {
  if (!diagnostics) return;
  if (httpPhase.exchange(phase, std::memory_order_relaxed) == phase && phase != 1) return;
  const auto id = caller();
  if (id != TaskId::ws) stage(id, taskStage, uint8_t(httpClass.load(std::memory_order_relaxed)));
}
inline BaseType_t take(SemaphoreHandle_t sem, TickType_t ticks, unsigned i) {
  const TaskId id=caller();
  auto& lock=locks[i];
  if (i && locks[0].owner.load()==unsigned(id)) ++lockOrderViolations;
  // Never take another diagnostics lock or change the original wait budget.
  const auto started=now();
  const bool waiting=ticks && lock.owner.load()!=255;
  if (waiting) stage(id,30,i+1);
  if (xSemaphoreTake(sem,ticks)!=pdTRUE) {
    ++lock.missed;
    finish(Metric(i*2),started);
    if (ticks) stage(id,31,i+1);
    return pdFALSE;
  }
  if (waiting) stage(id,32,i+1);
  lock.start=now();
  lock.owner.store(unsigned(id));
  lock.waited.store(lock.start-started);
  finish(Metric(i*2),started);
  return pdTRUE;
}
inline BaseType_t give(SemaphoreHandle_t sem, unsigned i) {
  auto& lock=locks[i];
  const auto started=lock.start;
  const auto elapsed=now()-started;
  lock.held.store(elapsed);
  lock.owner.store(255);
  const auto result=xSemaphoreGive(sem);
  if (samples) samples[i*2+1].push(elapsed,slowLimit(Metric(i*2+1)));
  return result;
}
inline bool IRAM_ATTR idle0() { idle[0].fetch_add(1,std::memory_order_relaxed); return true; }
inline bool IRAM_ATTR idle1() { idle[1].fetch_add(1,std::memory_order_relaxed); return true; }
inline std::atomic<uint32_t> samplerStack{0}, submits{0}, completed{0}, utc{0};
inline void sampler(void*) {
  for (;;) {
    samplerStack.store(uxTaskGetStackHighWaterMark(nullptr));
    for (unsigned i=0;i<3;++i) diagnostics->recordLock(i,locks[i].waited.load(),locks[i].held.load());
    diagnostics->sampleRuntime(uint32_t(esp_timer_get_time()/1000),httpPhase,httpStatus,submits,completed,utc);
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}
inline std::atomic<uint32_t> allocCount{0}, allocBytes{0}, allocCaps{0};
inline bool sampling=false, allocHook=false;
inline void IRAM_ATTR allocFailed(size_t bytes, uint32_t caps, const char*) {
  allocBytes.store(bytes,std::memory_order_relaxed);
  allocCaps.store(caps,std::memory_order_relaxed);
  allocCount.fetch_add(1,std::memory_order_relaxed);
}
template<class Console> void printMemory(Console& out) {
  constexpr auto dma=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA;
  constexpr auto psram=MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT;
  out.printf("PIXOVUE MEMORY dma_free=%u dma_min=%u psram_largest=%u psram_min=%u alloc_hook=%u alloc_fail=%u alloc_bytes=%u alloc_caps=%u sampler_stack=%u\n",
             unsigned(heap_caps_get_free_size(dma)),unsigned(heap_caps_get_minimum_free_size(dma)),
             unsigned(heap_caps_get_largest_free_block(psram)),unsigned(heap_caps_get_minimum_free_size(psram)),
             unsigned(allocHook),unsigned(allocCount),unsigned(allocBytes),unsigned(allocCaps),unsigned(samplerStack));
}
inline void begin(resetdiag::Diagnostics& instance) {
  allocHook=heap_caps_register_failed_alloc_callback(allocFailed)==ESP_OK;
  diagnostics=&instance;
  diagnostics->begin();
  attach(TaskId::loop);
  void* mem=heap_caps_calloc(Count,sizeof(Samples),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if (mem) samples=new(mem) Samples[Count]{};
  esp_register_freertos_idle_hook_for_cpu(idle0,0);
  esp_register_freertos_idle_hook_for_cpu(idle1,1);
  // No flash writes or console I/O on this PSRAM stack.
  sampling=xTaskCreatePinnedToCoreWithCaps(sampler,"px-sample",4096,nullptr,1,nullptr,tskNO_AFFINITY,
                                            MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)==pdPASS;
}
template<class Console> void print(Console& out,unsigned frames) {
  out.printf("PIXOVUE WDTSTATUS uptime_ms=%llu idle0=%u idle1=%u frames=%u sampler=%u metrics=%u order=%u\n",
             (unsigned long long)(esp_timer_get_time()/1000),unsigned(idle[0]),unsigned(idle[1]),frames,
             unsigned(sampling),unsigned(samples!=nullptr),unsigned(lockOrderViolations));
  for(unsigned i=0;i<3;++i) {
    auto& lock=locks[i];
    out.printf("PIXOVUE WDTLOCK id=%u owner=%u timeouts=%u wait_us=%u hold_us=%u\n",i,
               lock.owner.load(),lock.missed.load(),lock.waited.load(),lock.held.load());
  }
  out.printf("PIXOVUE WDTHTTP class=%u phase=%u status=%u cancelled=%u\n",
             unsigned(httpClass),unsigned(httpPhase),unsigned(httpStatus),unsigned(cancellations));
}
template<class Console> void printMetrics(Console& out,unsigned page) {
  if (!samples || page>=Count/4) return;
  for(unsigned i=page*4; i<page*4+4; ++i) {
    auto r=samples[i].read();
    out.printf("PIXOVUE WDTMETRIC id=%u count=%u p50_us=%u p95_us=%u p99_us=%u max_us=%u slow=%u\n",
               i,unsigned(r.count),unsigned(r.p50),unsigned(r.p95),unsigned(r.p99),unsigned(r.max),unsigned(r.slow));
  }
}
}
#define PX_TIME(metric) ::pixovue::wdt::Timer pxTimer##metric{::pixovue::wdt::metric}
#define PX_DIAG(...) do { __VA_ARGS__; } while(false)
#else
#define PX_TIME(metric) ((void)0)
#define PX_DIAG(...) ((void)0)
#endif
