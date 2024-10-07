#include "src/tracing/service/random.h"

namespace perfetto::tracing_service {

Random::~Random() = default;

RandomImpl::RandomImpl(uint32_t seed) : prng_(seed) {}
RandomImpl::~RandomImpl() = default;

double RandomImpl::GetValue() {
  return dist_(prng_);
}

}  // namespace perfetto::tracing_service
