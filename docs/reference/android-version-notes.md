# Android Version Notes
This page documents all the caveats of using Perfetto on older versions of
Android. Because of the yearly release cycle, it's often the case that a
feature is shipped but we later discover a bug/problem which makes the feature
not usable or needs to be used in a very specific way.

## U-
* On the CLONE_SNAPSHOT codepath, the trace UUID gets rewritten when the session
  is clone but a statsd atom linking the two is not emitted. This means we
  should be careful to exclude any "clone-only" sessions as being "failed"
  sessions.

## T-
* CLONE_SNAPSHOT was introduced in U so does not exist in T- and there is a
  subtle edge case which means it's quite dangerous to specify CLONE_SNAPSHOT
  on a config being seint to T- devices.

# P
* P does not support --txt so configs must be binary encoded.