// Host-build shim: esp-tflite-micro vendors flatbuffers HEADERS only, but
// flatbuffers' util.cpp (defining ClassicLocale's static instance, used by
// flexbuffers parsing in detection_postprocess.cc) is not part of the
// component tree. On ESP-IDF this is satisfied by the linker's
// --gc-sections dropping unreferenced sections; on the host link we provide
// the definitions here. Mirrors google/flatbuffers src/util.cpp.
#include "flatbuffers/util.h"

#if defined(FLATBUFFERS_LOCALE_INDEPENDENT) && (FLATBUFFERS_LOCALE_INDEPENDENT > 0)
namespace flatbuffers {
ClassicLocale::ClassicLocale() : locale_(newlocale(LC_ALL_MASK, "C", nullptr)) {}
ClassicLocale::~ClassicLocale() {
  if (locale_) {
    freelocale(locale_);
    locale_ = nullptr;
  }
}
ClassicLocale ClassicLocale::instance_;
}  // namespace flatbuffers
#endif
