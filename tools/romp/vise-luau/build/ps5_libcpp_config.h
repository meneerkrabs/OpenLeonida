// Adapt Homebrew's libc++ headers to the SDK's non-Apple target.
#include <__config_site>
#undef _LIBCPP_HAS_VENDOR_AVAILABILITY_ANNOTATIONS
#define _LIBCPP_HAS_VENDOR_AVAILABILITY_ANNOTATIONS 0
#undef _LIBCPP_PSTL_BACKEND_LIBDISPATCH
#define _LIBCPP_PSTL_BACKEND_SERIAL
