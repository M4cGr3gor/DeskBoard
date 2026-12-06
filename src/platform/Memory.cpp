#include "platform/Memory.h"

#include <windows.h>

void releaseFreeMemory() {
  HEAP_OPTIMIZE_RESOURCES_INFORMATION info{HEAP_OPTIMIZE_RESOURCES_CURRENT_VERSION, 0};
  HeapSetInformation(nullptr, HeapOptimizeResources, &info, sizeof info);
}
