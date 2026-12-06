#include "model/Dates.h"
#include "platform/Clock.h"
#include "testlib.h"

TEST(reloj_local_da_valores_razonables) {
  CHECK(isValid(localToday()));
  const UINT ms = msToNextMidnight();
  CHECK(ms >= 5000 && ms <= 86400000u + 5000u);  // nunca menos que el margen: un disparo adelantado no se repite en bucle
}
