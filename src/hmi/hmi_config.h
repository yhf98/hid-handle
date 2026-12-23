#ifndef __HMI_CONFIG_H__
#define __HMI_CONFIG_H__

#define OS_WINDOWS (0xF0)
#define OS_LINUX   (0xF1)
#define OS_RTOS    (0xF2)

#if defined(_WIN32) || defined(_WIN64)
#define _OS_TYPES_ OS_WINDOWS
#elif defined(__APPLE__) || defined(__linux__) || defined(__unix__)
#define _OS_TYPES_ OS_LINUX
#else
#define _OS_TYPES_ OS_RTOS
#endif

#endif
