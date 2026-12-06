#include "platform/Clock.h"

namespace {
constexpr UINT kMidnightMarginMs = 5000;
}

Date localToday() {
  SYSTEMTIME t;
  GetLocalTime(&t);
  return {t.wYear, t.wMonth, t.wDay};
}

UINT msToNextMidnight() {
  SYSTEMTIME t;
  GetLocalTime(&t);
  return static_cast<UINT>(msUntilMidnight(t.wHour, t.wMinute, t.wSecond, t.wMilliseconds)) + kMidnightMarginMs;
}
