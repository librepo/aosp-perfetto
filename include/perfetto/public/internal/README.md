# Perfetto public/internal guide

This folder contains headers that are required to implement the
public-facing tracing API efficiently but that are not part of
the API surface.

In an ideal world there would be no need of these headers and everything would
be handle via forward-declarations and PIMPL patterns.
Unfortunately, however, PIMPL cannot be used for inline functions, where the implementation needs to be exposed in the public headers, which in turn need to
depend on the memory layout of structs/classes.


Rules:
- All classes / types declared in this folder must be wrapped in the
  ::perfetto::internal namespace.
- Both public and internal .h headers must not pull other perfetto headers
  (even base/) outside of /public/ (with the exclusion of protozero, which
  should be moved to public as well soon).
- .cc files instead can depend on other perfetto classes.
- Embedders must not depend or rely on the declarations of internal types.
- Internal types cannot be used as input, output or return arguments of public
  API functions.
- Internal types cannot be directly exposed to virtual methods that are
  intended to be overridden by the embedder (e.g. TracingBackend's methods).
  For these the solution is to create a matching non-internal base class with
  a static factory method.
   
