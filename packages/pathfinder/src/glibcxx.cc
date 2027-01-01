// Explicit instantiation of forward compatibility hook
// `std::basic_format_arg<Context>::_M_handle_unrecognized`, to avoid libstdc++ 16 dependency
#include <version>
#if _GLIBCXX_RELEASE >= 16
#undef _GLIBCXX_EXTERN_TEMPLATE
#define _GLIBCXX_EXTERN_TEMPLATE 0
#include <format> // IWYU pragma: keep

template std::basic_format_arg<std::format_context>::handle
std::basic_format_arg<std::format_context>::_M_handle_unrecognized() const;
#ifdef _GLIBCXX_USE_WCHAR_T
template std::basic_format_arg<std::wformat_context>::handle
std::basic_format_arg<std::wformat_context>::_M_handle_unrecognized() const;
#endif
#endif
