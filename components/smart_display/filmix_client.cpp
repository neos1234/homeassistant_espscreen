// Compile-time inclusion of the panel-local Filmix website client; tests/test_filmix_protocol.cpp covers its protocol helpers.
#ifdef USE_ESP32
#include "filmix_client.h"
static_assert(static_cast<int>(filmix::WebsiteClient::State::READY) != 0, "Filmix website client is part of the ESP32 firmware");
#endif
