#include "ThreadPriority.h"

#if defined (__APPLE__)
 #include <pthread/qos.h>
#elif defined (_WIN32)
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#elif defined (__linux__)
 #include <pthread.h>
 #include <sched.h>
 #include <sys/resource.h>
 #include <sys/syscall.h>
 #include <unistd.h>
#endif

namespace ts
{
void runBelowAudio()
{
   #if defined (__APPLE__)
    pthread_set_qos_class_self_np (QOS_CLASS_UTILITY, 0);
   #elif defined (_WIN32)
    SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
   #elif defined (__linux__)
    // Batch scheduling and a lower priority; threads this one starts (ONNX Runtime's, ggml's) inherit both.
    sched_param none {};
    pthread_setschedparam (pthread_self(), SCHED_BATCH, &none);
    setpriority (PRIO_PROCESS, (id_t) syscall (SYS_gettid), 10);   // Linux nice values are per thread
   #endif
}
}
