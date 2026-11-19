#pragma once

/* Keep the application source buildable with an older pinned SDK while using
 * the shared platform profile when the new AppKit header is available. */
#if __has_include(<cm0/platform.h>)
#include <cm0/platform.h>
#endif

#ifndef LILYGO_UI_DEFAULT_MODEM_PATH
#define LILYGO_UI_DEFAULT_MODEM_PATH "/dev/ttyACM0"
#endif
