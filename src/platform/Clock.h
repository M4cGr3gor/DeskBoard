#pragma once
// Fecha local y espera hasta la próxima medianoche (para el único temporizador del calendario).
#include <windows.h>

#include "model/Dates.h"

Date localToday();
// Milisegundos hasta la próxima medianoche local más 5 s de margen: al dispararse, el día ya ha cambiado.
UINT msToNextMidnight();
