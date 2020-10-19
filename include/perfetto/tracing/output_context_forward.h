namespace perfetto {

class OutputContext;

// Main method for writing a given object into a trace.
template <class T>
void Write(T&&, OutputContext context);

// Helper class to allow users to define a way to write a given object into
// a trace by specializing it.
//
// Each specialization should define `static void Convert(OutputContext context,
// const T& value) method, which will be detected and used by the implementation
// of the Write() function above. const reference is optional, but highly
// recommended (and don't forget `static`).
//
// Defining `T::Convert(perfetto::OutputContext context) const` method achieves
// the same result and is generally simpler to write, so it's recommended to use
// it when possible instead.
//
// Also note that the iterable types have a default "natural" way to be written
// into a trace (of course, only if the underlying type can be written into a
// trace). You can still overwrite TraceFormatTraits for it to provide
// additional information.
template <typename T, class = void>
struct TraceFormatTraits;

}  // namespace perfetto
