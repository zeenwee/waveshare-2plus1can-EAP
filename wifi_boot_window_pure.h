#pragma once

#include <stdint.h>

// Each MCU boot starts a new dashboard window. Saving a duration or
// refreshing the dashboard keeps the same origin. Zero means unlimited.

static constexpr uint16_t WIFI_BOOT_WINDOW_UNLIMITED_PURE = 0u;
static constexpr uint16_t WIFI_BOOT_WINDOW_MAX_MINUTES_PURE = 240u;
static constexpr uint16_t WIFI_BOOT_WINDOW_DEFAULT_MINUTES_PURE = 10u;

static inline bool wifiBootWindowMinutesValidPure(uint16_t minutes) {
  return minutes <= WIFI_BOOT_WINDOW_MAX_MINUTES_PURE;
}

static inline uint16_t wifiBootWindowMinutesSanitizePure(uint16_t minutes) {
  return wifiBootWindowMinutesValidPure(minutes)
      ? minutes : WIFI_BOOT_WINDOW_DEFAULT_MINUTES_PURE;
}

static inline uint64_t wifiBootWindowElapsedMsPure(uint64_t nowMs,
                                                   uint64_t bootMs) {
  return nowMs - bootMs;
}

// True once the window has closed. Unlimited windows never expire.
static inline bool wifiBootWindowExpiredPure(uint64_t nowMs, uint64_t bootMs,
                                             uint16_t minutes) {
  if (minutes == WIFI_BOOT_WINDOW_UNLIMITED_PURE) return false;
  const uint32_t windowMs = (uint32_t)minutes * 60000UL;
  return wifiBootWindowElapsedMsPure(nowMs, bootMs) >= windowMs;
}

// Seconds left in the window, rounded up. 0 means "closed or unlimited";
// callers distinguish the two with wifiBootWindowMinutes.
static inline uint32_t wifiBootWindowRemainingSecPure(uint64_t nowMs,
                                                       uint64_t bootMs,
                                                       uint16_t minutes) {
  if (minutes == WIFI_BOOT_WINDOW_UNLIMITED_PURE) return 0u;
  const uint64_t elapsed = wifiBootWindowElapsedMsPure(nowMs, bootMs);
  const uint32_t windowMs = (uint32_t)minutes * 60000UL;
  if (elapsed >= windowMs) return 0u;
  return (windowMs - elapsed + 999UL) / 1000UL;
}
